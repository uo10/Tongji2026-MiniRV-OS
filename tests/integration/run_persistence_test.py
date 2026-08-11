#!/usr/bin/env python3
"""Boot the same temporary fs image twice and verify bitmap persistence."""

import argparse
import os
import queue
import shutil
import subprocess
import tempfile
import threading
import time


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


def read_stream(stream, chunks):
    try:
        while True:
            chunk = stream.read(4096)
            if not chunk:
                break
            chunks.put(chunk)
    finally:
        chunks.put(None)


def process_group_options():
    if os.name == "nt":
        return {"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP}
    return {"start_new_session": True}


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
        bufsize=0,
        **process_group_options(),
    )
    chunks = queue.Queue()
    reader = threading.Thread(
        target=read_stream,
        args=(process.stdout, chunks),
        daemon=True,
    )
    reader.start()
    output = bytearray()
    deadline = time.monotonic() + timeout

    try:
        while time.monotonic() < deadline:
            try:
                chunk = chunks.get(timeout=0.05)
            except queue.Empty:
                chunk = b""
            if chunk is None:
                break
            if chunk:
                output.extend(chunk)
            decoded = output.decode("latin-1", errors="replace")
            if "[FAIL]" in decoded or expected in decoded:
                break
            if process.poll() is not None:
                break
    finally:
        stop_process(process)
        reader.join(timeout=1)
        if process.stdout is not None:
            process.stdout.close()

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
        prefix="minirv-persistence-", suffix=".img", delete=False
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
