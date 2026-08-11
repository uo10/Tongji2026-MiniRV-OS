#!/usr/bin/env python3
"""Run one MiniRV-OS stage-1 integration test kernel under QEMU."""

import argparse
import os
import shutil
import socket
import subprocess
import tempfile
import time


STANDARD_MARKERS = [
    "[PASS] uart",
    "[PASS] console",
    "[PASS] virtio",
    "[PASS] buffer_cache",
    "[PASS] superblock",
    "[PASS] bitmap",
    "[PASS] cache_miss",
    "[PASS] cache_unique",
    "[PASS] cache_hit",
    "[PASS] cache_release",
    "[PASS] bitmap_sequence",
    "[PASS] bitmap_reuse",
    "[PASS] bitmap_flush",
    "[PASS] block_bounds",
    "[PASS] buffer_exhaustion",
    "[PASS] duplicate_release_safe",
    "[PASS] console_input",
    "[PASS] stage1_integration",
]

EXHAUSTION_MARKERS = [
    "[PASS] uart",
    "[PASS] virtio",
    "[PASS] buffer_cache",
    "[PASS] superblock",
    "[PASS] bitmap",
    "[PASS] bitmap_enospc",
]


def stop_process(process):
    if process.poll() is not None:
        return
    try:
        if os.name == "nt":
            process.terminate()
        else:
            os.killpg(process.pid, 15)
        process.wait(timeout=3)
    except (OSError, subprocess.TimeoutExpired):
        try:
            if os.name == "nt":
                process.kill()
            else:
                os.killpg(process.pid, 9)
            process.wait(timeout=3)
        except (OSError, subprocess.TimeoutExpired):
            pass


def process_group_options():
    if os.name == "nt":
        return {"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP}
    return {"start_new_session": True}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--kernel", required=True)
    parser.add_argument("--image", required=True)
    parser.add_argument(
        "--mode", choices=("standard", "exhaustion"), required=True
    )
    parser.add_argument("--timeout", type=int, default=15)
    parser.add_argument(
        "--qemu-path", default=shutil.which("qemu-system-riscv64")
    )
    args = parser.parse_args()

    if args.qemu_path is None:
        print("[FAIL] qemu-system-riscv64 not found")
        return 2

    for path in (args.kernel, args.image):
        if not os.path.exists(path):
            print(f"[FAIL] required file not found: {path}")
            return 2

    image_file = tempfile.NamedTemporaryFile(
        prefix="minirv-stage1-", suffix=".img", delete=False
    )
    temporary_image = image_file.name
    image_file.close()
    shutil.copyfile(args.image, temporary_image)

    listener = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    listener.bind(("127.0.0.1", 0))
    listener.listen(1)
    serial_port = listener.getsockname()[1]

    command = [
        args.qemu_path,
        "-machine", "virt",
        "-global", "virtio-mmio.force-legacy=true",
        "-bios", "none",
        "-kernel", args.kernel,
        "-drive", f"file={temporary_image},format=raw,if=none,id=minirvfs",
        "-device", "virtio-blk-device,drive=minirvfs,bus=virtio-mmio-bus.0",
        "-display", "none",
        "-chardev",
        (
            "socket,id=minirvserial,host=127.0.0.1,"
            f"port={serial_port},nodelay=on"
        ),
        "-serial", "chardev:minirvserial",
        "-monitor", "none",
    ]

    print(f"[TEST] Starting QEMU ({args.mode})")
    process = subprocess.Popen(
        command,
        stdin=subprocess.DEVNULL,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        **process_group_options(),
    )
    listener.settimeout(min(3, args.timeout))
    try:
        serial, _ = listener.accept()
    except socket.timeout:
        listener.close()
        stop_process(process)
        os.unlink(temporary_image)
        print("[FAIL] QEMU did not connect its serial channel")
        return 1
    finally:
        listener.close()
    serial.settimeout(0.05)

    required = (
        STANDARD_MARKERS if args.mode == "standard" else EXHAUSTION_MARKERS
    )
    output = bytearray()
    input_sent = False
    deadline = time.monotonic() + args.timeout

    try:
        while time.monotonic() < deadline:
            try:
                chunk = serial.recv(4096)
            except socket.timeout:
                chunk = b""
            except (ConnectionResetError, OSError):
                break

            if chunk:
                output.extend(chunk)

            decoded = output.decode("latin-1", errors="replace")
            if "[FAIL]" in decoded:
                break

            if (
                args.mode == "standard"
                and not input_sent
                and "[READY] console-input" in decoded
            ):
                try:
                    serial.sendall(b"abc\x08d\n")
                    input_sent = True
                except OSError:
                    break

            if all(marker in decoded for marker in required):
                break

            if process.poll() is not None:
                break
    finally:
        serial.close()
        stop_process(process)
        try:
            os.unlink(temporary_image)
        except FileNotFoundError:
            pass

    decoded = output.decode("latin-1", errors="replace")
    missing = [marker for marker in required if marker not in decoded]

    for line in decoded.splitlines():
        if "[TEST]" in line or "[PASS]" in line or "[FAIL]" in line:
            print(line.strip())

    if "[FAIL]" in decoded or missing:
        if missing:
            print("[FAIL] missing markers: " + ", ".join(missing))
        return 1

    print(f"[PASS] stage1_{args.mode}_runner")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
