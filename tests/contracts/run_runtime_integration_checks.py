#!/usr/bin/env python3
"""Validate the production A/B link and module ownership contracts."""

import argparse
import pathlib
import re
import subprocess
import sys


REQUIRED_OBJECTS = (
    "uart.o", "console.o", "virtio_blk.o", "buffer_cache.o",
    "superblock.o", "bitmap.o", "inode.o", "directory.o", "path.o",
    "pipe.o", "file.o", "namespace.o", "process_io.o", "file_syscalls.o",
)

REQUIRED_CORE_SYMBOLS = (
    "memory_system_init", "page_alloc", "page_free", "memory_total_pages",
    "memory_free_pages", "address_space_create", "address_space_destroy",
    "copy_from_user", "copy_to_user", "copy_string_from_user",
    "spinlock_init", "spinlock_acquire", "spinlock_release",
    "spinlock_holding", "sleeplock_init", "sleeplock_acquire",
    "sleeplock_release", "process_system_init", "process_current",
    "process_current_address_space", "process_current_io",
    "process_current_id", "process_sleep", "process_wakeup", "process_fork",
    "process_create_first_user", "process_exec_syscall",
    "process_syscalls_register", "process_exit", "process_wait",
    "scheduler_system_init", "scheduler_run", "scheduler_yield",
    "trap_system_init", "trap_cpu_init", "trap_handle_user",
    "trap_handle_kernel", "trap_return_to_user", "syscall_system_init",
    "syscall_dispatch", "syscall_register", "syscall_get_i32",
    "syscall_get_address", "syscall_get_string",
)

REQUIRED_IO_SYMBOLS = (
    "uart_init_early", "uart_put_char", "console_system_init", "console_read",
    "console_write", "block_device_system_init",
    "block_device_capacity_blocks", "block_device_read", "block_device_write",
    "buffer_cache_system_init", "filesystem_init_early",
    "filesystem_init_late", "vfs_open_kernel", "vfs_read_at",
    "vfs_close_kernel", "process_io_create", "process_io_clone",
    "process_io_destroy", "process_io_install_file", "process_io_acquire_file",
    "process_io_close_file", "file_syscalls_register",
)


def symbol_names(nm, path, undefined):
    arguments = [nm, "-g"]
    arguments.append("-u" if undefined else "--defined-only")
    arguments.append(str(path))
    result = subprocess.run(
        arguments, check=True, capture_output=True, text=True
    )
    return {
        line.split()[-1]
        for line in result.stdout.splitlines()
        if line.split()
    }


def require_symbols(names, required, owner):
    missing = sorted(set(required) - names)
    if missing:
        raise RuntimeError(
            "{} is missing required symbols: {}".format(owner, ", ".join(missing))
        )


def source_files(directory, extensions):
    return (
        path for path in directory.rglob("*")
        if path.is_file() and path.suffix in extensions
    )


def resolve_include(root, source, include_path):
    if include_path.startswith(("kernel/", "boot/", "user/")):
        candidate = root / include_path
    else:
        candidate = source.parent / include_path
    return candidate.resolve() if candidate.is_file() else None


def is_within(path, parent):
    try:
        path.relative_to(parent)
        return True
    except ValueError:
        return False


def assert_no_private_cross_includes(root, owner_root, forbidden_root, owner):
    include_pattern = re.compile(r'^\s*#\s*include\s*"([^"]+)"')
    violations = []
    for source in source_files(owner_root, {".c", ".h", ".S"}):
        for line in source.read_text(encoding="utf-8").splitlines():
            match = include_pattern.match(line)
            if not match:
                continue
            resolved = resolve_include(root, source, match.group(1))
            if resolved is not None and is_within(resolved, forbidden_root):
                violations.append("{}: {}".format(source, line))
    if violations:
        raise RuntimeError(
            "{} contains private cross-includes: {}".format(
                owner, "; ".join(violations)
            )
        )


def assert_no_temporary_externs(root, core_root, io_root):
    allowed_symbols = ("user_trap_vector", "user_trap_return_asm")
    extern_pattern = re.compile(r"^\s*extern\s+")
    violations = []
    for directory in (root / "boot", core_root, io_root):
        for source in source_files(directory, {".c"}):
            if "tests" in source.parts:
                continue
            for line_number, line in enumerate(
                source.read_text(encoding="utf-8").splitlines(), start=1
            ):
                if not extern_pattern.match(line):
                    continue
                if any(
                    re.search(r"\b{}\s*\(".format(symbol), line)
                    for symbol in allowed_symbols
                ):
                    continue
                violations.append("{}:{}".format(source, line_number))
    if violations:
        raise RuntimeError(
            "Temporary extern declarations found: {}".format(
                ", ".join(violations)
            )
        )


def assert_no_conflict_markers(root):
    marker_pattern = re.compile(br"^(<<<<<<< |>>>>>>> |=======$)")
    for path in root.rglob("*"):
        if not path.is_file() or {".git", "build"}.intersection(path.parts):
            continue
        if any(marker_pattern.match(line) for line in path.read_bytes().splitlines()):
            raise RuntimeError(
                "Unresolved merge conflict markers remain in the repository."
            )


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--nm", required=True)
    parser.add_argument("--core-elf", required=True, type=pathlib.Path)
    parser.add_argument(
        "--io-object-directory", required=True, type=pathlib.Path
    )
    args = parser.parse_args()

    root = pathlib.Path(__file__).resolve().parents[2]
    core_root = (root / "kernel/core").resolve()
    io_root = (root / "kernel/io").resolve()
    core_elf = args.core_elf.resolve()
    io_directory = args.io_object_directory.resolve()

    if not core_elf.is_file():
        raise RuntimeError("Core ELF not found: {}".format(core_elf))
    if not io_directory.is_dir():
        raise RuntimeError(
            "I/O object directory not found: {}".format(io_directory)
        )
    if (root / "kernel/kernel_build_helper.h").exists():
        raise RuntimeError("Transitional kernel_build_helper.h must not exist.")

    io_objects = []
    for name in REQUIRED_OBJECTS:
        path = io_directory / name
        if not path.is_file():
            raise RuntimeError("Missing I/O production object: {}".format(path))
        io_objects.append(path)

    core_defined = symbol_names(args.nm, core_elf, False)
    core_undefined = symbol_names(args.nm, core_elf, True)
    if core_undefined:
        raise RuntimeError(
            "Integrated production ELF has unresolved symbols: {}".format(
                ", ".join(sorted(core_undefined))
            )
        )

    io_defined = set()
    io_undefined = set()
    for path in io_objects:
        io_defined.update(symbol_names(args.nm, path, False))
        io_undefined.update(symbol_names(args.nm, path, True))
    unresolved = sorted(io_undefined - core_defined - io_defined)
    if unresolved:
        raise RuntimeError(
            "Unresolved B production dependencies: {}".format(", ".join(unresolved))
        )

    require_symbols(core_defined, REQUIRED_CORE_SYMBOLS, "A core ELF")
    require_symbols(io_defined, REQUIRED_IO_SYMBOLS, "B I/O objects")
    assert_no_private_cross_includes(root, core_root, io_root, "A core")
    assert_no_private_cross_includes(root, io_root, core_root, "B I/O")
    assert_no_temporary_externs(root, core_root, io_root)
    assert_no_conflict_markers(root)

    print("A/B integrated production link and symbol closure: PASS")
    print("A/B required interface ownership: PASS")
    print("Private include and temporary extern boundaries: PASS")
    print("Transitional helper and conflict-marker audit: PASS")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, RuntimeError, subprocess.CalledProcessError) as error:
        print("ERROR: {}".format(error), file=sys.stderr)
        sys.exit(1)
