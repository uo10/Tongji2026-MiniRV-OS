#!/usr/bin/env python3
"""Boot the production image and verify interrupt-driven shell input."""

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


def receive_until(serial, output, marker, deadline, start_offset=0):
    if marker in output[start_offset:]:
        return True

    while time.monotonic() < deadline:
        try:
            chunk = serial.recv(4096)
        except socket.timeout:
            continue
        except OSError:
            return False

        if chunk == b"":
            return False
        output.extend(chunk)
        if marker in output[start_offset:]:
            return True

    return False


def main():
    parser = argparse.ArgumentParser(
        description="MiniRV-OS production shell integration test"
    )
    parser.add_argument("--kernel", required=True)
    parser.add_argument("--image", required=True)
    parser.add_argument("--timeout", type=int, default=20)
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
            print("ERROR: required file not found: {}".format(path))
            return 2

    temporary_image_file = tempfile.NamedTemporaryFile(
        prefix="minirv-system-test-",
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
        "-m", "128M",
        "-smp", "4",
        "-drive",
        "file={},format=raw,if=none,id=minirvfs".format(
            temporary_image
        ),
        "-device",
        "virtio-blk-device,drive=minirvfs,bus=virtio-mmio-bus.0",
        "-display", "none",
        "-chardev",
        (
            "socket,id=minirvserial,host=127.0.0.1,"
            "port={},nodelay=on".format(serial_port)
        ),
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
    listener.settimeout(min(5, args.timeout))
    serial = None
    output = bytearray()

    try:
        try:
            serial, _ = listener.accept()
        except socket.timeout:
            print("FAIL: QEMU serial channel did not connect")
            return 1
        finally:
            listener.close()

        serial.settimeout(0.1)
        deadline = time.monotonic() + args.timeout
        if not receive_until(serial, output, b"MiniRV-OS shell", deadline):
            print("FAIL: production image did not reach the shell")
            return 1
        if not receive_until(serial, output, b"$ ", deadline):
            print("FAIL: shell prompt was not emitted")
            return 1

        command_start = len(output)
        serial.sendall(b"help\n")
        if not receive_until(
            serial,
            output,
            b"builtins: cd exit help",
            deadline,
            command_start,
        ):
            print("FAIL: shell did not process interrupt-driven input")
            return 1
        if not receive_until(
            serial,
            output,
            b"$ ",
            deadline,
            command_start,
        ):
            print("FAIL: shell did not return to its prompt")
            return 1

        command_output = bytes(output[command_start:])
        if not command_output.startswith(b"help\r\n"):
            print("FAIL: UART input was not echoed")
            return 1

        print("Production boot to /init and /sh: PASS")
        print("UART interrupt, console wakeup, and shell help: PASS")
        return 0
    finally:
        if serial is not None:
            serial.close()
        listener.close()
        stop_process(process)
        try:
            os.unlink(temporary_image)
        except FileNotFoundError:
            pass


if __name__ == "__main__":
    sys.exit(main())
