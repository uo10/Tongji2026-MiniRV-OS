#!/usr/bin/env python3
"""Run the MiniRV legacy VirtIO Block integration test under QEMU."""

import argparse
import os
import shutil
import socket
import subprocess
import sys
import tempfile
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


def process_group_options():
    if os.name == "nt":
        return {"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP}
    return {"start_new_session": True}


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
        delete=False,
    )
    temporary_image = temporary_image_file.name
    temporary_image_file.close()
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
        "-device",
        "virtio-blk-device,drive=minirvfs,bus=virtio-mmio-bus.0",
        "-display", "none",
        "-chardev",
        (
            "socket,id=minirvserial,host=127.0.0.1,"
            f"port={serial_port},nodelay=on"
        ),
        "-serial", "chardev:minirvserial",
        "-monitor", "none",
    ]

    print(f"[TEST] Starting QEMU: {' '.join(command)}")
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
        stop_process(process)
        os.unlink(temporary_image)
        print("[TEST] RESULT: FAIL (serial channel did not connect)")
        return 1
    finally:
        listener.close()
    serial.settimeout(0.05)

    output = bytearray()
    passed = False
    failed = False
    deadline = time.monotonic() + args.timeout

    try:
        while time.monotonic() < deadline:
            try:
                chunk = serial.recv(4096)
            except socket.timeout:
                chunk = None
            except OSError:
                break
            if chunk == b"":
                break
            if chunk:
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
        serial.close()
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
