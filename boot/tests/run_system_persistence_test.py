#!/usr/bin/env python3
"""Boot one writable production image twice and verify Shell persistence."""

import argparse
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import time

from run_system_integration_test import (
    abnormal_output,
    process_group_options,
    receive_until,
    run_shell_command,
    stop_process,
)


class BootFailure(Exception):
    def __init__(self, message, output):
        super().__init__(message)
        self.output = output


def start_qemu(arguments, image):
    listener = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    listener.bind(("127.0.0.1", 0))
    listener.listen(1)
    port = listener.getsockname()[1]
    command = [
        arguments.qemu_path,
        "-machine", "virt",
        "-global", "virtio-mmio.force-legacy=true",
        "-bios", "none",
        "-kernel", arguments.kernel,
        "-m", arguments.memory,
        "-smp", str(arguments.cpus),
        "-drive", "file={},format=raw,if=none,id=minirvfs".format(image),
        "-device", "virtio-blk-device,drive=minirvfs,bus=virtio-mmio-bus.0",
        "-display", "none",
        "-chardev", (
            "socket,id=minirvserial,host=127.0.0.1,"
            "port={},nodelay=on".format(port)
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
    serial = None
    output = bytearray()
    try:
        listener.settimeout(min(5, arguments.timeout))
        serial, _ = listener.accept()
        serial.settimeout(0.1)
        deadline = time.monotonic() + arguments.timeout
        if not receive_until(serial, output, b"MiniRV-OS shell", deadline):
            raise BootFailure("production image did not reach the shell", output)
        if not receive_until(serial, output, b"$ ", deadline):
            raise BootFailure("shell prompt was not emitted", output)
        return process, serial, output
    except (OSError, socket.timeout) as error:
        if serial is not None:
            serial.close()
        stop_process(process)
        raise BootFailure("QEMU UART connection failed: {}".format(error), output)
    except BootFailure:
        if serial is not None:
            serial.close()
        stop_process(process)
        raise
    finally:
        listener.close()


def stop_session(process, serial):
    if serial is not None:
        serial.close()
    stop_process(process)


def write_log(prefix, phase, output):
    if prefix is None:
        return
    path = os.path.abspath("{}-boot{}.log".format(prefix, phase))
    directory = os.path.dirname(path)
    if directory:
        os.makedirs(directory, exist_ok=True)
    with open(path, "wb") as log_file:
        log_file.write(output)
    print("UART persistence log {}: {}".format(phase, path))


def main():
    parser = argparse.ArgumentParser(
        description="MiniRV-OS production reboot persistence test"
    )
    parser.add_argument("--kernel", required=True)
    parser.add_argument("--image", required=True)
    parser.add_argument("--qemu-path", required=True)
    parser.add_argument("--cpus", type=int, default=1)
    parser.add_argument("--memory", default="128M")
    parser.add_argument("--timeout", type=int, default=20)
    parser.add_argument("--log-prefix")
    arguments = parser.parse_args()

    if arguments.cpus < 1:
        print("ERROR: --cpus must be at least 1")
        return 2
    for path in (arguments.kernel, arguments.image):
        if not os.path.exists(path):
            print("ERROR: required file not found: {}".format(path))
            return 2

    image_file = tempfile.NamedTemporaryFile(
        prefix="minirv-shell-persistence-", suffix=".img", delete=False
    )
    temporary_image = image_file.name
    image_file.close()
    shutil.copyfile(arguments.image, temporary_image)

    outputs = [bytearray(), bytearray()]
    process = None
    serial = None
    try:
        process, serial, outputs[0] = start_qemu(arguments, temporary_image)
        if not run_shell_command(
            serial,
            outputs[0],
            "echo persistent-across-reboot > persist.txt",
            b"",
            arguments.timeout,
        ):
            raise BootFailure("could not create persist.txt", outputs[0])
        if not run_shell_command(
            serial,
            outputs[0],
            "cat persist.txt",
            b"persistent-across-reboot\r\n",
            arguments.timeout,
        ):
            raise BootFailure("persist.txt mismatch before reboot", outputs[0])
        stop_session(process, serial)
        process = None
        serial = None

        process, serial, outputs[1] = start_qemu(arguments, temporary_image)
        if not run_shell_command(
            serial,
            outputs[1],
            "cat persist.txt",
            b"persistent-across-reboot\r\n",
            arguments.timeout,
        ):
            raise BootFailure("persist.txt mismatch after reboot", outputs[1])

        for output in outputs:
            marker = abnormal_output(output)
            if marker is not None:
                raise BootFailure(
                    "abnormal kernel output: {}".format(
                        marker.decode("ascii")
                    ),
                    output,
                )
        print("Same-image Shell reboot persistence: PASS")
        return 0
    except BootFailure as error:
        print("FAIL: {}".format(error))
        return 1
    finally:
        if process is not None:
            stop_session(process, serial)
        write_log(arguments.log_prefix, 1, outputs[0])
        write_log(arguments.log_prefix, 2, outputs[1])
        try:
            os.unlink(temporary_image)
        except FileNotFoundError:
            pass


if __name__ == "__main__":
    sys.exit(main())
