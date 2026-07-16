#!/usr/bin/env python3
"""Run the MiniRV legacy VirtIO Block integration test under QEMU."""

import argparse
import os
import select
import shutil
import signal
import subprocess
import sys
import tempfile
import time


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
    parser = argparse.ArgumentParser(
        description="MiniRV legacy VirtIO Block QEMU test"
    )
    parser.add_argument("--kernel", required=True)
    parser.add_argument("--image", required=True)
    parser.add_argument("--timeout", type=int, default=10)
    parser.add_argument(
        "--qemu-path",
        default=shutil.which("qemu-system-riscv64"),
    )
    args = parser.parse_args()

    if args.qemu_path is None:
        print("ERROR: qemu-system-riscv64 not found")
        return 2

    for path in (args.kernel, args.image):
        if not os.path.exists(path):
            print(f"ERROR: required file not found: {path}")
            return 2

    temporary_image_file = tempfile.NamedTemporaryFile(
        prefix="minirv-block-test-",
        suffix=".img",
        dir="/tmp",
        delete=False,
    )
    temporary_image = temporary_image_file.name
    temporary_image_file.close()
    shutil.copyfile(args.image, temporary_image)

    command = [
        args.qemu_path,
        "-machine", "virt",
        "-global", "virtio-mmio.force-legacy=true",
        "-bios", "none",
        "-kernel", args.kernel,
        "-drive", f"file={temporary_image},format=raw,if=none,id=minirvfs",
        "-device",
        "virtio-blk-device,drive=minirvfs,bus=virtio-mmio-bus.0",
        "-display", "none",
        "-serial", "stdio",
        "-monitor", "none",
    ]

    print(f"[TEST] Starting QEMU: {' '.join(command)}")
    environment = os.environ.copy()
    environment["TMPDIR"] = "/tmp"
    process = subprocess.Popen(
        command,
        stdin=subprocess.DEVNULL,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        start_new_session=True,
        bufsize=0,
        env=environment,
    )

    output = bytearray()
    passed = False
    failed = False
    deadline = time.monotonic() + args.timeout

    try:
        while time.monotonic() < deadline:
            if process.stdout is None:
                break

            readable, _, _ = select.select([process.stdout], [], [], 0.05)
            if readable:
                chunk = os.read(process.stdout.fileno(), 4096)
                if not chunk:
                    break
                output.extend(chunk)

                failure_offset = output.find(b"[block-test] fail:")
                if (
                    failure_offset >= 0
                    and output.find(b"\n", failure_offset) >= 0
                ):
                    failed = True
                    break
                if b"[block-test] pass" in output:
                    passed = True
                    break

            if process.poll() is not None:
                break
    finally:
        stop_process(process)
        try:
            os.unlink(temporary_image)
        except FileNotFoundError:
            pass

    decoded = output.decode("latin-1", errors="replace")

    if passed and not failed:
        print("[TEST] ============================================")
        print("[TEST] RESULT: PASS")
        print("[TEST] ============================================")
        for line in decoded.splitlines():
            if "[block-test]" in line:
                print(f"[TEST]   {line.strip()}")
        return 0

    print("[TEST] ============================================")
    if failed:
        print("[TEST] RESULT: FAIL (kernel reported failure)")
    else:
        print(f"[TEST] RESULT: TIMEOUT/EXIT after {args.timeout}s")
    print("[TEST] ============================================")
    print(decoded)
    return 1


if __name__ == "__main__":
    sys.exit(main())
