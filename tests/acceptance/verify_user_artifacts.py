#!/usr/bin/env python3
"""Verify MiniRV user ELF metadata and exact filesystem image contents."""

from __future__ import annotations

import argparse
import struct
import subprocess
from pathlib import Path


BLOCK_SIZE = 1024
DIRECT_BLOCKS = 12
INODE_SIZE = 64
DIR_ENTRY_SIZE = 32
PROGRAMS = ("init", "sh", "echo", "cat", "mkdir", "rm", "ls")
REQUIRED_SYMBOLS = {
    "init": ("minirv_fork", "minirv_exec", "minirv_wait", "minirv_exit"),
    "sh": (
        "minirv_fork",
        "minirv_exec",
        "minirv_wait",
        "minirv_pipe",
        "minirv_dup",
        "minirv_chdir",
        "minirv_open",
        "minirv_create",
    ),
    "echo": ("minirv_write",),
    "cat": ("minirv_open", "minirv_read", "minirv_write"),
    "mkdir": ("minirv_mkdir",),
    "rm": ("minirv_unlink",),
    "ls": ("minirv_readdir",),
}


def fail(message: str) -> None:
    raise SystemExit(f"[FAIL] {message}")


def run_text(arguments: list[str]) -> str:
    result = subprocess.run(
        arguments,
        check=False,
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
    )
    if result.returncode != 0:
        fail(f"command failed: {' '.join(arguments)}\n{result.stdout}")
    return result.stdout


def verify_elf(prefix: str, path: Path) -> None:
    if not path.is_file():
        fail(f"missing ELF: {path}")
    header = run_text([f"{prefix}readelf", "-h", str(path)])
    required = (
        "Class:                             ELF64",
        "Data:                              2's complement, little endian",
        "Machine:                           RISC-V",
        "Entry point address:               0x10000",
    )
    for marker in required:
        if marker not in header:
            fail(f"{path.name}: missing ELF marker: {marker.strip()}")
    program_headers = run_text([f"{prefix}readelf", "-l", str(path)])
    if "LOAD" not in program_headers or "R E" not in program_headers:
        fail(f"{path.name}: missing executable PT_LOAD")
    undefined = run_text([f"{prefix}nm", "-u", str(path)]).strip()
    if undefined:
        fail(f"{path.name}: undefined symbols:\n{undefined}")
    symbols = run_text([f"{prefix}nm", str(path)])
    for symbol in REQUIRED_SYMBOLS[path.stem]:
        if symbol not in symbols:
            fail(f"{path.name}: missing runtime call chain symbol {symbol}")


def inode_at(image: bytes, inode_start: int, inode_number: int) -> tuple:
    per_block = BLOCK_SIZE // INODE_SIZE
    block = inode_start + inode_number // per_block
    offset = block * BLOCK_SIZE + (inode_number % per_block) * INODE_SIZE
    return struct.unpack_from("<HHHHI13I", image, offset)


def inode_bytes(image: bytes, inode: tuple) -> bytes:
    size = inode[4]
    pointers = inode[5:]
    blocks = list(pointers[:DIRECT_BLOCKS])
    if size > DIRECT_BLOCKS * BLOCK_SIZE:
        indirect_block = pointers[DIRECT_BLOCKS]
        if indirect_block == 0:
            fail("large inode has no indirect block")
        count = (size + BLOCK_SIZE - 1) // BLOCK_SIZE - DIRECT_BLOCKS
        blocks.extend(
            struct.unpack_from(
                f"<{count}I", image, indirect_block * BLOCK_SIZE
            )
        )
    data = bytearray()
    for block in blocks[: (size + BLOCK_SIZE - 1) // BLOCK_SIZE]:
        if block == 0:
            fail("file inode contains a zero data block")
        data.extend(image[block * BLOCK_SIZE : (block + 1) * BLOCK_SIZE])
    return bytes(data[:size])


def bitmap_used(image: bytes, bitmap_start: int, block: int) -> bool:
    byte = image[bitmap_start * BLOCK_SIZE + block // 8]
    return (byte & (1 << (block % 8))) != 0


def verify_image(image_path: Path, user_dir: Path) -> None:
    image = image_path.read_bytes()
    if len(image) < 2 * BLOCK_SIZE:
        fail("filesystem image is too small")
    superblock = struct.unpack_from("<13I", image, BLOCK_SIZE)
    magic, version, total, block_size = superblock[:4]
    inode_start = superblock[5]
    bitmap_start = superblock[7]
    journal_start = superblock[9]
    journal_blocks = superblock[10]
    data_start = superblock[11]
    if magic != 0x4D525646 or version != 2 or block_size != BLOCK_SIZE:
        fail("invalid filesystem superblock")
    if journal_blocks != 13 or data_start != journal_start + journal_blocks:
        fail("invalid filesystem journal layout")
    if len(image) != total * BLOCK_SIZE:
        fail("filesystem image length does not match superblock")

    root = inode_at(image, inode_start, 1)
    if root[0] != 1 or root[4] < (2 + len(PROGRAMS)) * DIR_ENTRY_SIZE:
        fail("root inode does not contain all user programs")
    root_data = inode_bytes(image, root)
    entries: dict[str, int] = {}
    for offset in range(0, len(root_data), DIR_ENTRY_SIZE):
        inode_number = struct.unpack_from("<I", root_data, offset)[0]
        raw_name = root_data[offset + 4 : offset + DIR_ENTRY_SIZE]
        name = raw_name.split(b"\0", 1)[0].decode("ascii")
        if inode_number != 0:
            entries[name] = inode_number

    for name in PROGRAMS:
        if name not in entries:
            fail(f"image is missing /{name}")
        inode = inode_at(image, inode_start, entries[name])
        if inode[0] != 2 or inode[3] != 1:
            fail(f"/{name}: invalid inode type or link count")
        expected = (user_dir / f"{name}.elf").read_bytes()
        actual = inode_bytes(image, inode)
        if actual != expected:
            fail(f"/{name}: image bytes differ from host ELF")
        for block in inode[5 : 5 + DIRECT_BLOCKS]:
            if block != 0 and not bitmap_used(image, bitmap_start, block):
                fail(f"/{name}: data block {block} is free in bitmap")
        indirect = inode[5 + DIRECT_BLOCKS]
        if indirect != 0 and not bitmap_used(image, bitmap_start, indirect):
            fail(f"/{name}: indirect block is free in bitmap")

    if not bitmap_used(image, bitmap_start, data_start):
        fail("root directory block is free in bitmap")
    for block in range(journal_start, journal_start + journal_blocks):
        if not bitmap_used(image, bitmap_start, block):
            fail(f"journal block {block} is free in bitmap")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--image", type=Path, required=True)
    parser.add_argument("--user-dir", type=Path, required=True)
    parser.add_argument(
        "--tool-prefix", default="riscv64-unknown-elf-"
    )
    arguments = parser.parse_args()

    for program in PROGRAMS:
        verify_elf(
            arguments.tool_prefix,
            arguments.user_dir / f"{program}.elf",
        )
    shell_disassembly = run_text(
        [
            f"{arguments.tool_prefix}objdump",
            "-d",
            str(arguments.user_dir / "sh.elf"),
        ]
    )
    if "ecall" not in shell_disassembly or "<minirv_syscall6>" not in shell_disassembly:
        fail("shell ELF does not contain the runtime syscall entry")
    verify_image(arguments.image, arguments.user_dir)
    print("[PASS] seven user ELF files are valid and match fs.img exactly")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
