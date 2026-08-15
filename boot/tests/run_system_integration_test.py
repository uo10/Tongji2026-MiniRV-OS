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


def run_shell_command(serial, output, command, expected, timeout):
    start = len(output)
    serial.sendall(command.encode("ascii") + b"\n")
    marker = command.encode("ascii") + b"\r\n" + expected + b"$ "
    if not receive_until(
        serial,
        output,
        marker,
        time.monotonic() + timeout,
        start,
    ):
        return False
    return bytes(output[start:]).startswith(marker)


def abnormal_output(output):
    lowered = bytes(output).lower()
    markers = (
        b"panic",
        b"fatal",
        b"unexpected trap",
        b"kernel trap",
        b"exception trap",
        b"deadlock",
    )
    return next((marker for marker in markers if marker in lowered), None)


def main():
    parser = argparse.ArgumentParser(
        description="MiniRV-OS production shell integration test"
    )
    parser.add_argument("--kernel", required=True)
    parser.add_argument("--image", required=True)
    parser.add_argument("--timeout", type=int, default=20)
    parser.add_argument("--cpus", type=int, default=1)
    parser.add_argument("--memory", default="128M")
    parser.add_argument("--log")
    parser.add_argument(
        "--qemu-path",
        default=shutil.which("qemu-system-riscv64"),
    )
    args = parser.parse_args()

    if args.qemu_path is None:
        print("ERROR: qemu-system-riscv64 not found")
        return 2
    if args.cpus < 1:
        print("ERROR: --cpus must be at least 1")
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
        "-m", args.memory,
        "-smp", str(args.cpus),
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

        command_start = len(output)
        serial.sendall(b"echo hello\n")
        if not receive_until(
            serial,
            output,
            b"echo hello\r\nhello\r\n$ ",
            deadline,
            command_start,
        ):
            print("FAIL: /echo did not run through fork, exec, and wait")
            return 1

        command_output = bytes(output[command_start:])
        if not command_output.startswith(b"echo hello\r\nhello\r\n$ "):
            print("FAIL: unexpected /echo output or missing shell prompt")
            return 1

        shell_cases = (
            ("mkdir demo", b""),
            ("echo persistent > demo/a.txt", b""),
            ("cat demo/a.txt", b"persistent\r\n"),
            ("ls demo", b"a.txt\r\n"),
            ("echo pipe-test | cat", b"pipe-test\r\n"),
            ("rm demo/a.txt", b""),
            ("ls demo", b""),
        )
        for command_text, expected_output in shell_cases:
            if not run_shell_command(
                serial,
                output,
                command_text,
                expected_output,
                args.timeout,
            ):
                print("FAIL: shell command did not complete: {}".format(
                    command_text
                ))
                return 1

        for stress_index in range(100):
            command_text = "echo stress-{:03d}".format(stress_index)
            expected_output = "stress-{:03d}\r\n".format(
                stress_index
            ).encode("ascii")
            if not run_shell_command(
                serial,
                output,
                command_text,
                expected_output,
                args.timeout,
            ):
                print("FAIL: shell stress command did not complete: {}".format(
                    command_text
                ))
                return 1

        abnormal_marker = abnormal_output(output)
        if abnormal_marker is not None:
            print("FAIL: abnormal kernel output was observed: {}".format(
                abnormal_marker.decode("ascii")
            ))
            return 1

        print("Production boot to /init and /sh: PASS")
        print("UART interrupt, console wakeup, and shell help: PASS")
        print("Shell fork, exec /echo, wait, and prompt recovery: PASS")
        print("Directory ABI and required shell command closure: PASS")
        print("100-command process and resource stability loop: PASS")
        return 0
    finally:
        if args.log is not None:
            log_path = os.path.abspath(args.log)
            os.makedirs(os.path.dirname(log_path), exist_ok=True)
            with open(log_path, "wb") as log_file:
                log_file.write(output)
            print("UART log: {}".format(log_path))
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
