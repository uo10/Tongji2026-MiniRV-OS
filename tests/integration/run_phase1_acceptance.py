#!/usr/bin/env python3
"""Print a stable module-level acceptance report for MiniRV-OS Phase 1."""

import argparse
import subprocess
import sys


MODULES = [
    ("UART", ["[PASS] uart"]),
    ("Console", ["[PASS] console", "[PASS] console_input"]),
    ("VirtIO", ["[PASS] virtio", "[PASS] block_bounds"]),
    ("Superblock", ["[PASS] superblock"]),
    (
        "BlockCache",
        [
            "[PASS] buffer_cache",
            "[PASS] cache_miss",
            "[PASS] cache_unique",
            "[PASS] cache_hit",
            "[PASS] cache_release",
            "[PASS] buffer_exhaustion",
            "[PASS] duplicate_release_safe",
        ],
    ),
    (
        "Bitmap",
        [
            "[PASS] bitmap",
            "[PASS] bitmap_sequence",
            "[PASS] bitmap_reuse",
            "[PASS] bitmap_flush",
        ],
    ),
]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--kernel", required=True)
    parser.add_argument("--image", required=True)
    parser.add_argument("--timeout", type=int, default=15)
    parser.add_argument("--qemu-path", default=None)
    args = parser.parse_args()

    command = [
        sys.executable,
        "run_stage1_tests.py",
        "--kernel",
        args.kernel,
        "--image",
        args.image,
        "--mode",
        "standard",
        "--timeout",
        str(args.timeout),
    ]
    if args.qemu_path is not None:
        command.extend(["--qemu-path", args.qemu_path])

    completed = subprocess.run(
        command,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        check=False,
    )
    output = completed.stdout

    results = []
    for name, markers in MODULES:
        passed = all(marker in output for marker in markers)
        results.append((name, passed))

    all_passed = (
        completed.returncode == 0
        and "[FAIL]" not in output
        and all(passed for _, passed in results)
    )

    print("=== MiniRV-OS Phase1 Test ===")
    print()
    for name, passed in results:
        print(f"{name:<16} {'PASS' if passed else 'FAIL'}")
    print()

    if all_passed:
        print("ALL TEST PASSED")
        return 0

    print("TEST FAILED")
    failed_modules = [name for name, passed in results if not passed]
    if failed_modules:
        print("Failed modules: " + ", ".join(failed_modules))
    print()
    print("--- Detailed test output ---")
    print(output.rstrip())
    print("--- End detailed test output ---")
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
