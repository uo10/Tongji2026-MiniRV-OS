#!/usr/bin/env python3
"""Inject a committed redo transaction and verify production recovery."""

import argparse
import os
import shutil
import socket
import struct
import subprocess
import tempfile
import time
import zlib

from run_system_integration_test import (
    abnormal_output,
    process_group_options,
    receive_until,
    stop_process,
)


BLOCK_SIZE = 1024
FS_MAGIC = 0x4D525646
FS_VERSION = 2
JOURNAL_MAGIC = 0x4D524A4C
JOURNAL_VERSION = 1
JOURNAL_MAX_ENTRIES = 12
INODE_SIZE = 64
DIR_ENTRY_SIZE = 32
ROOT_INODE = 1
PROBE_NAME = b"journal.txt"
PROBE_CONTENT = b"recovered-by-journal\n"


def inode_location(superblock, inode_number):
    inode_start = superblock[5]
    per_block = BLOCK_SIZE // INODE_SIZE
    return inode_start + inode_number // per_block, inode_number % per_block


def inode_unpack(block, index):
    return list(struct.unpack_from("<4HI13I", block, index * INODE_SIZE))


def inode_pack(block, index, inode):
    struct.pack_into("<4HI13I", block, index * INODE_SIZE, *inode)


def stage_committed_transaction(image_path):
    image = bytearray(image_path.read_bytes())
    superblock = struct.unpack_from("<13I", image, BLOCK_SIZE)
    if superblock[0] != FS_MAGIC or superblock[1] != FS_VERSION:
        raise RuntimeError("image is not a MiniRV-OS v2 filesystem")
    total_blocks = superblock[2]
    inode_count = superblock[4]
    bitmap_start = superblock[7]
    journal_start = superblock[9]
    journal_blocks = superblock[10]
    data_start = superblock[11]
    if journal_blocks != JOURNAL_MAX_ENTRIES + 1:
        raise RuntimeError("unexpected journal geometry")

    def read_block(number):
        start = number * BLOCK_SIZE
        return bytearray(image[start : start + BLOCK_SIZE])

    payloads = {}

    root_block_number, root_index = inode_location(superblock, ROOT_INODE)
    root_block = read_block(root_block_number)
    root_inode = inode_unpack(root_block, root_index)
    root_size = root_inode[4]
    root_data_block = root_inode[5]
    if root_inode[0] != 1 or root_size + DIR_ENTRY_SIZE > BLOCK_SIZE:
        raise RuntimeError("root directory cannot accept recovery probe")

    free_inode = None
    for inode_number in range(2, inode_count):
        block_number, index = inode_location(superblock, inode_number)
        inode = inode_unpack(read_block(block_number), index)
        if inode[0] == 0:
            free_inode = inode_number
            break
    if free_inode is None:
        raise RuntimeError("no free inode for recovery probe")

    bitmap_block = read_block(bitmap_start)
    free_data_block = None
    for block_number in range(data_start + 1, total_blocks):
        byte_index = block_number // 8
        bit = 1 << (block_number % 8)
        if bitmap_block[byte_index] & bit == 0:
            bitmap_block[byte_index] |= bit
            free_data_block = block_number
            break
    if free_data_block is None:
        raise RuntimeError("no free data block for recovery probe")
    payloads[bitmap_start] = bitmap_block

    probe_inode_block_number, probe_index = inode_location(
        superblock, free_inode
    )
    probe_inode_block = payloads.get(
        probe_inode_block_number, read_block(probe_inode_block_number)
    )
    probe_inode = [2, 0, 0, 1, len(PROBE_CONTENT)] + [0] * 13
    probe_inode[5] = free_data_block
    inode_pack(probe_inode_block, probe_index, probe_inode)
    payloads[probe_inode_block_number] = probe_inode_block

    root_block = payloads.get(root_block_number, root_block)
    root_inode = inode_unpack(root_block, root_index)
    root_inode[4] = root_size + DIR_ENTRY_SIZE
    inode_pack(root_block, root_index, root_inode)
    payloads[root_block_number] = root_block

    root_directory = read_block(root_data_block)
    entry_offset = root_size
    struct.pack_into("<I", root_directory, entry_offset, free_inode)
    root_directory[
        entry_offset + 4 : entry_offset + 4 + len(PROBE_NAME)
    ] = PROBE_NAME
    payloads[root_data_block] = root_directory

    probe_data = bytearray(BLOCK_SIZE)
    probe_data[: len(PROBE_CONTENT)] = PROBE_CONTENT
    payloads[free_data_block] = probe_data

    if len(payloads) > JOURNAL_MAX_ENTRIES:
        raise RuntimeError("recovery fixture exceeds journal capacity")
    home_blocks = list(payloads)
    crc_values = [zlib.crc32(payloads[block]) for block in home_blocks]
    padded_homes = home_blocks + [0] * (JOURNAL_MAX_ENTRIES - len(home_blocks))
    padded_crc = crc_values + [0] * (JOURNAL_MAX_ENTRIES - len(crc_values))
    header_values = [
        JOURNAL_MAGIC,
        JOURNAL_VERSION,
        0x10203040,
        len(home_blocks),
        *padded_homes,
        *padded_crc,
        0,
    ]
    header = bytearray(struct.pack("<29I", *header_values))
    struct.pack_into("<I", header, len(header) - 4, zlib.crc32(header))

    for index, home_block in enumerate(home_blocks):
        start = (journal_start + 1 + index) * BLOCK_SIZE
        image[start : start + BLOCK_SIZE] = payloads[home_block]
    header_block = bytearray(BLOCK_SIZE)
    header_block[: len(header)] = header
    start = journal_start * BLOCK_SIZE
    image[start : start + BLOCK_SIZE] = header_block
    image_path.write_bytes(image)
    return journal_start


def run_qemu(args, image_path):
    listener = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    listener.bind(("127.0.0.1", 0))
    listener.listen(1)
    port = listener.getsockname()[1]
    command = [
        args.qemu_path,
        "-machine", "virt",
        "-global", "virtio-mmio.force-legacy=true",
        "-bios", "none",
        "-kernel", args.kernel,
        "-m", args.memory,
        "-smp", str(args.cpus),
        "-drive", f"file={image_path},format=raw,if=none,id=minirvfs",
        "-device", "virtio-blk-device,drive=minirvfs,bus=virtio-mmio-bus.0",
        "-display", "none",
        "-chardev",
        f"socket,id=minirvserial,host=127.0.0.1,port={port},nodelay=on",
        "-serial", "chardev:minirvserial",
        "-monitor", "none",
        "-no-reboot",
    ]
    process = subprocess.Popen(
        command,
        stdin=subprocess.DEVNULL,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        **process_group_options(),
    )
    output = bytearray()
    serial = None
    try:
        listener.settimeout(min(5, args.timeout))
        serial, _ = listener.accept()
        serial.settimeout(0.1)
        deadline = time.monotonic() + args.timeout
        if not receive_until(serial, output, b"MiniRV-OS shell", deadline):
            return False, output
        if not receive_until(serial, output, b"$ ", deadline):
            return False, output
        start = len(output)
        serial.sendall(b"cat journal.txt\n")
        marker = b"cat journal.txt\r\n" + PROBE_CONTENT.replace(b"\n", b"\r\n") + b"$ "
        if not receive_until(serial, output, marker, deadline, start):
            return False, output
        return abnormal_output(output) is None, output
    finally:
        listener.close()
        if serial is not None:
            serial.close()
        stop_process(process)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--kernel", required=True)
    parser.add_argument("--image", required=True)
    parser.add_argument("--qemu-path", required=True)
    parser.add_argument("--cpus", type=int, default=1)
    parser.add_argument("--memory", default="128M")
    parser.add_argument("--timeout", type=int, default=20)
    parser.add_argument("--log")
    args = parser.parse_args()

    temporary = tempfile.NamedTemporaryFile(
        prefix="minirv-journal-recovery-", suffix=".img", delete=False
    )
    temporary.close()
    shutil.copyfile(args.image, temporary.name)
    output = bytearray()
    try:
        from pathlib import Path

        image_path = Path(temporary.name)
        journal_start = stage_committed_transaction(image_path)
        passed, output = run_qemu(args, image_path)
        image = image_path.read_bytes()
        clean_header = image[
            journal_start * BLOCK_SIZE : (journal_start + 1) * BLOCK_SIZE
        ]
        if not passed or any(clean_header):
            print("FAIL: production journal recovery")
            return 1
        print("Committed redo replay and journal clearing: PASS")
        return 0
    finally:
        if args.log:
            with open(args.log, "wb") as log_file:
                log_file.write(output)
        try:
            os.unlink(temporary.name)
        except FileNotFoundError:
            pass


if __name__ == "__main__":
    raise SystemExit(main())
