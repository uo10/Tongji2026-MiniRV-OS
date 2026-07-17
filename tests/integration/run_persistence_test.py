#!/usr/bin/env python3
"""Boot the same temporary fs image twice and verify bitmap persistence."""

import argparse
import os
import select
import shutil
import signal
import subprocess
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


def run_phase(qemu, kernel, image, expected, timeout):
    command = [
        qemu,
        "-machine", "virt",
        "-global", "virtio-mmio.force-legacy=true",
        "-bios", "none",
        "-kernel", kernel,
        "-drive", f"file={image},format=raw,if=none,id=minirvfs",
        "-device", "virtio-blk-device,drive=minirvfs,bus=virtio-mmio-bus.0",
        "-display", "none",
        "-serial", "stdio",
        "-monitor", "none",
    ]
    process = subprocess.Popen(
        command,
        stdin=subprocess.DEVNULL,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        start_new_session=True,
        bufsize=0,
    )
    output = bytearray()
    deadline = time.monotonic() + timeout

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
            decoded = output.decode("latin-1", errors="replace")
            if "[FAIL]" in decoded or expected in decoded:
                break
            if process.poll() is not None:
                break
    finally:
        stop_process(process)

    decoded = output.decode("latin-1", errors="replace")
    for line in decoded.splitlines():
        if "[TEST]" in line or "[PASS]" in line or "[FAIL]" in line:
            print(line.strip())
    return "[FAIL]" not in decoded and expected in decoded


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--kernel", required=True)
    parser.add_argument("--image", required=True)
    parser.add_argument("--timeout", type=int, default=15)
    parser.add_argument(
        "--qemu-path", default=shutil.which("qemu-system-riscv64")
    )
    args = parser.parse_args()

    if args.qemu_path is None:
        print("[FAIL] qemu-system-riscv64 not found")
        return 2

    image_file = tempfile.NamedTemporaryFile(
        prefix="minirv-persistence-", suffix=".img", dir="/tmp", delete=False
    )
    temporary_image = image_file.name
    image_file.close()
    shutil.copyfile(args.image, temporary_image)

    try:
        print("[TEST] persistence boot 1")
        if not run_phase(
            args.qemu_path,
            args.kernel,
            temporary_image,
            "[PASS] persistence_write",
            args.timeout,
        ):
            print("[FAIL] persistence boot 1")
            return 1

        print("[TEST] persistence boot 2")
        if not run_phase(
            args.qemu_path,
            args.kernel,
            temporary_image,
            "[PASS] persistence_read",
            args.timeout,
        ):
            print("[FAIL] persistence boot 2")
            return 1
    finally:
        try:
            os.unlink(temporary_image)
        except FileNotFoundError:
            pass

    print("[PASS] bitmap_persistence")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
