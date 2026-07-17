#!/usr/bin/env python3
"""Run one MiniRV-OS stage-1 integration test kernel under QEMU."""

import argparse
import errno
import os
import pty
import shutil
import signal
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
        os.killpg(process.pid, signal.SIGTERM)
        process.wait(timeout=3)
    except (ProcessLookupError, subprocess.TimeoutExpired):
        try:
            os.killpg(process.pid, signal.SIGKILL)
            process.wait(timeout=3)
        except (ProcessLookupError, subprocess.TimeoutExpired):
            pass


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
        prefix="minirv-stage1-", suffix=".img", dir="/tmp", delete=False
    )
    temporary_image = image_file.name
    image_file.close()
    shutil.copyfile(args.image, temporary_image)

    master_fd, slave_fd = pty.openpty()
    command = [
        args.qemu_path,
        "-machine", "virt",
        "-global", "virtio-mmio.force-legacy=true",
        "-bios", "none",
        "-kernel", args.kernel,
        "-drive", f"file={temporary_image},format=raw,if=none,id=minirvfs",
        "-device", "virtio-blk-device,drive=minirvfs,bus=virtio-mmio-bus.0",
        "-display", "none",
        "-serial", f"/dev/fd/{slave_fd}",
        "-monitor", "none",
    ]

    print(f"[TEST] Starting QEMU ({args.mode})")
    process = subprocess.Popen(
        command,
        stdin=subprocess.DEVNULL,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        pass_fds=(slave_fd,),
        start_new_session=True,
    )
    os.close(slave_fd)
    os.set_blocking(master_fd, False)

    required = (
        STANDARD_MARKERS if args.mode == "standard" else EXHAUSTION_MARKERS
    )
    output = bytearray()
    input_sent = False
    deadline = time.monotonic() + args.timeout

    try:
        while time.monotonic() < deadline:
            try:
                chunk = os.read(master_fd, 4096)
            except OSError as error:
                if error.errno in (errno.EAGAIN, errno.EIO):
                    time.sleep(0.02)
                    continue
                raise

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
                os.write(master_fd, b"abc\x08d\n")
                input_sent = True

            if all(marker in decoded for marker in required):
                break

            if process.poll() is not None:
                break
    finally:
        os.close(master_fd)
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
