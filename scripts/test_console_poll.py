#!/usr/bin/env python3
"""
QEMU UART/Console 轮询冒烟测试脚本。

启动专用 QEMU 测试内核，通过伪终端发送字符序列，
验证内核 UART → Console polling 集成链路。

用法:
    python3 scripts/test_console_poll.py [--kernel KERNEL_ELF] [--timeout SECONDS]
    python3 scripts/test_console_poll.py --qemu-path /usr/bin/qemu-system-riscv64

测试序列:
    发送: a b c Backspace(0x08) d Enter(\\n)
    预期: [io-test] ready → [io-test] line=abd → [io-test] pass

要求:
    - Python 3.6+
    - Windows 或 POSIX 环境（使用随机本机 TCP 串口通道）
    - QEMU RISC-V (qemu-system-riscv64)
    - 已通过 MINIRV_CONSOLE_POLL_TEST 编译的测试内核 ELF
"""

import os
import sys
import time
import argparse
import socket
import subprocess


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


def find_qemu():
    """查找 qemu-system-riscv64 可执行文件。"""
    candidates = [
        'qemu-system-riscv64',
        '/usr/bin/qemu-system-riscv64',
        '/usr/local/bin/qemu-system-riscv64',
    ]
    for path in candidates:
        try:
            subprocess.run([path, '--version'],
                           stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL,
                           timeout=5)
            return path
        except (FileNotFoundError, subprocess.TimeoutExpired,
                PermissionError):
            continue
    return None


def main():
    parser = argparse.ArgumentParser(
        description='QEMU UART/Console Polling Smoke Test'
    )
    parser.add_argument(
        '--kernel', default='build/test-kernel.elf',
        help='Path to test kernel ELF (default: build/test-kernel.elf)'
    )
    parser.add_argument(
        '--qemu-path', default=None,
        help='Path to qemu-system-riscv64 (auto-detected if omitted)'
    )
    parser.add_argument(
        '--timeout', type=int, default=10,
        help='Test timeout in seconds (default: 10)'
    )
    parser.add_argument(
        '--machine', default='virt',
        help='QEMU machine type (default: virt)'
    )
    args = parser.parse_args()

    # ---- 查找 QEMU ----
    qemu_path = args.qemu_path or find_qemu()
    if qemu_path is None:
        print("ERROR: qemu-system-riscv64 not found.")
        print("Install it or specify --qemu-path.")
        print("  Debian/Ubuntu: apt install qemu-system-misc")
        print("  Arch: pacman -S qemu-system-riscv")
        sys.exit(2)

    # ---- 检查内核 ELF ----
    if not os.path.exists(args.kernel):
        print(f"ERROR: kernel ELF not found: {args.kernel}")
        print("Build it first with the MINIRV_CONSOLE_POLL_TEST macro.")
        print("See docs/TEST_UART_CONSOLE.md for build instructions.")
        sys.exit(2)

    listener = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    listener.bind(("127.0.0.1", 0))
    listener.listen(1)
    serial_port = listener.getsockname()[1]

    # ---- 启动 QEMU ----
    qemu_cmd = [
        qemu_path,
        '-machine', args.machine,
        '-bios', 'none',
        '-kernel', args.kernel,
        '-display', 'none',
        '-chardev',
        (
            'socket,id=minirvserial,host=127.0.0.1,'
            f'port={serial_port},nodelay=on'
        ),
        '-serial', 'chardev:minirvserial',
        '-monitor', 'none',
    ]

    print(f"[TEST] Starting QEMU: {' '.join(qemu_cmd)}")
    print(f"[TEST] Timeout: {args.timeout}s")

    qemu_proc = subprocess.Popen(
        qemu_cmd,
        stdin=subprocess.DEVNULL,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        **process_group_options(),
    )

    listener.settimeout(min(3, args.timeout))
    try:
        serial, _ = listener.accept()
    except socket.timeout:
        stop_process(qemu_proc)
        print("[TEST] RESULT: FAIL (serial channel did not connect)")
        return 1
    finally:
        listener.close()
    serial.settimeout(0.05)

    # ---- 测试状态 ----
    all_output = b''
    ready_seen = False
    input_sent = False
    test_passed = False
    test_failed = False
    start_time = time.time()

    # 发送序列: a, b, c, Backspace(0x08), d, Enter(0x0a)
    char_sequence = [b'a', b'b', b'c', b'\x08', b'd', b'\n']
    char_index = 0
    last_send_time = 0.0

    # ---- 主循环 ----
    try:
        while True:
            elapsed = time.time() - start_time

            # 超时检查
            if elapsed > args.timeout:
                print(f"\n[TEST] ============================================")
                print(f"[TEST] TIMEOUT after {args.timeout}s")
                print(f"[TEST] ============================================")
                print(f"[TEST] Markers seen:")
                print(f"[TEST]   [io-test] ready: {'YES' if ready_seen else 'NO'}")
                print(f"[TEST]   input sent:      {'YES' if input_sent else 'NO'}")
                print(f"[TEST]   [io-test] pass:  {'YES' if test_passed else 'NO'}")
                print(f"[TEST]   [io-test] fail:  {'YES' if test_failed else 'NO'}")
                print(f"[TEST] --- Full serial output ---")
                print(all_output.decode('latin-1', errors='replace'))
                print(f"[TEST] --- End serial output ---")
                print(f"[TEST] QEMU exit status: {qemu_proc.poll()}")
                sys.exit(1)

            # 读取 QEMU 串口输出
            try:
                data = serial.recv(4096)
            except socket.timeout:
                data = None
            except OSError:
                break

            if data == b'':
                break
            if data:

                all_output += data

                # 检测 [io-test] ready
                if not ready_seen and b'[io-test] ready' in all_output:
                    ready_seen = True
                    print("[TEST] Got '[io-test] ready' signal")
                    last_send_time = time.time()

                # 检测 [io-test] pass
                if b'[io-test] pass' in all_output:
                    test_passed = True
                    break

                # 检测 [io-test] fail
                if b'[io-test] fail' in all_output:
                    test_failed = True
                    break

            # 发送字符序列（在 ready 后逐字符发送，每个间隔 50ms）
            if ready_seen and char_index < len(char_sequence):
                now = time.time()
                if now - last_send_time >= 0.05:
                    ch = char_sequence[char_index]
                    try:
                        serial.sendall(ch)
                    except OSError:
                        break
                    char_index += 1
                    last_send_time = now
                    if char_index == 1:
                        input_sent = True

    finally:
        # ---- 清理 ----
        serial.close()
        stop_process(qemu_proc)

    # ---- 结果判定 ----
    if test_passed:
        print("[TEST] ============================================")
        print("[TEST] RESULT: PASS")
        print("[TEST] ============================================")
        # 打印关键行
        for line in all_output.decode('latin-1', errors='replace').split('\n'):
            if '[io-test]' in line:
                print(f"[TEST]   {line.strip()}")
        sys.exit(0)
    elif test_failed:
        print("[TEST] ============================================")
        print("[TEST] RESULT: FAIL (kernel reported fail)")
        print("[TEST] ============================================")
        print(all_output.decode('latin-1', errors='replace'))
        sys.exit(1)
    else:
        print("[TEST] ============================================")
        print("[TEST] RESULT: FAIL (no pass/fail marker)")
        print("[TEST] ============================================")
        print(all_output.decode('latin-1', errors='replace'))
        sys.exit(1)


if __name__ == '__main__':
    main()
