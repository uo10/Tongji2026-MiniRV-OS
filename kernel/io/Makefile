# kernel/io 模块构建检查。
#
# 顶层 Makefile 只负责转发；本文件维护块设备和文件系统子模块的
# RISC-V freestanding 编译参数、依赖关系与构建产物。

RISCV_CC ?= riscv64-unknown-elf-gcc

ROOT_DIR := ../..
BUILD_DIR ?= $(ROOT_DIR)/build/io

KERNEL_CPPFLAGS := -I$(ROOT_DIR) -I$(ROOT_DIR)/kernel/include
KERNEL_CFLAGS := -std=c11 -Wall -Wextra -Werror \
	-march=rv64imac_zicsr_zifencei \
	-mabi=lp64 \
	-mcmodel=medany \
	-mno-relax \
	-ffreestanding \
	-nostdlib \
	-fno-builtin \
	-fno-common \
	-fno-pie \
	-fno-stack-protector \
	-fno-asynchronous-unwind-tables \
	-ffunction-sections \
	-fdata-sections

UART_SOURCE := uart/uart.c
UART_HEADERS := uart/uart_internal.h \
	console/console_internal.h \
	$(ROOT_DIR)/kernel/include/api/io/console.h \
	$(ROOT_DIR)/kernel/include/base/types.h
UART_OBJECT := $(BUILD_DIR)/uart.o

CONSOLE_SOURCE := console/console.c
CONSOLE_HEADERS := console/console_internal.h \
	uart/uart_internal.h \
	$(ROOT_DIR)/kernel/include/api/core/process.h \
	$(ROOT_DIR)/kernel/include/api/core/sync.h \
	$(ROOT_DIR)/kernel/include/api/core/usercopy.h \
	$(ROOT_DIR)/kernel/include/api/io/console.h \
	$(ROOT_DIR)/kernel/include/base/error.h
CONSOLE_OBJECT := $(BUILD_DIR)/console.o

BLOCK_SOURCE := block/virtio_blk.c
BLOCK_HEADERS := block/virtio_blk_internal.h \
	$(ROOT_DIR)/kernel/include/api/io/storage.h \
	$(ROOT_DIR)/kernel/include/base/error.h \
	filesystem/fs_format.h
BLOCK_OBJECT := $(BUILD_DIR)/virtio_blk.o

BUFFER_CACHE_SOURCE := buffer_cache/buffer_cache.c
BUFFER_CACHE_HEADERS := buffer_cache/buffer_cache_internal.h \
	filesystem/fs_format.h \
	$(ROOT_DIR)/kernel/include/api/core/sync.h \
	$(ROOT_DIR)/kernel/include/api/io/storage.h \
	$(ROOT_DIR)/kernel/include/base/error.h
BUFFER_CACHE_OBJECT := $(BUILD_DIR)/buffer_cache.o

JOURNAL_SOURCE := fs_journal/journal.c
JOURNAL_HEADERS := fs_journal/journal_internal.h \
	buffer_cache/buffer_cache_internal.h \
	filesystem/fs_format.h \
	$(ROOT_DIR)/kernel/include/api/core/sync.h \
	$(ROOT_DIR)/kernel/include/api/io/storage.h \
	$(ROOT_DIR)/kernel/include/base/error.h
JOURNAL_OBJECT := $(BUILD_DIR)/journal.o

SUPERBLOCK_SOURCE := filesystem/superblock.c
SUPERBLOCK_HEADERS := filesystem/superblock_internal.h \
	filesystem/bitmap_internal.h \
	filesystem/fs_format.h \
	fs_journal/journal_internal.h \
	buffer_cache/buffer_cache_internal.h \
	$(ROOT_DIR)/kernel/include/api/core/sync.h \
	$(ROOT_DIR)/kernel/include/api/io/storage.h \
	$(ROOT_DIR)/kernel/include/base/error.h
SUPERBLOCK_OBJECT := $(BUILD_DIR)/superblock.o

BITMAP_SOURCE := filesystem/bitmap.c
BITMAP_HEADERS := filesystem/bitmap_internal.h \
	filesystem/superblock_internal.h \
	filesystem/fs_format.h \
	fs_journal/journal_internal.h \
	buffer_cache/buffer_cache_internal.h \
	$(ROOT_DIR)/kernel/include/api/core/sync.h \
	$(ROOT_DIR)/kernel/include/api/io/storage.h \
	$(ROOT_DIR)/kernel/include/base/error.h
BITMAP_OBJECT := $(BUILD_DIR)/bitmap.o

INODE_SOURCE := filesystem/inode.c
INODE_HEADERS := filesystem/inode_internal.h \
	filesystem/bitmap_internal.h \
	filesystem/superblock_internal.h \
	filesystem/fs_format.h \
	fs_journal/journal_internal.h \
	buffer_cache/buffer_cache_internal.h \
	$(ROOT_DIR)/kernel/include/api/core/sync.h \
	$(ROOT_DIR)/kernel/include/base/error.h
INODE_OBJECT := $(BUILD_DIR)/inode.o

DIRECTORY_SOURCE := filesystem/directory.c
DIRECTORY_HEADERS := filesystem/directory_internal.h \
	filesystem/inode_internal.h \
	filesystem/superblock_internal.h \
	filesystem/fs_format.h \
	$(ROOT_DIR)/kernel/include/base/error.h
DIRECTORY_OBJECT := $(BUILD_DIR)/directory.o

PATH_SOURCE := filesystem/path.c
PATH_HEADERS := filesystem/path_internal.h \
	filesystem/directory_internal.h \
	filesystem/inode_internal.h \
	filesystem/fs_format.h \
	$(ROOT_DIR)/kernel/include/base/constants.h \
	$(ROOT_DIR)/kernel/include/base/error.h
PATH_OBJECT := $(BUILD_DIR)/path.o

PIPE_SOURCE := filesystem/pipe.c
PIPE_HEADERS := filesystem/pipe_internal.h \
	$(ROOT_DIR)/kernel/include/api/core/process.h \
	$(ROOT_DIR)/kernel/include/api/core/sync.h \
	$(ROOT_DIR)/kernel/include/base/error.h
PIPE_OBJECT := $(BUILD_DIR)/pipe.o

FILE_SOURCE := filesystem/file.c
FILE_HEADERS := filesystem/file_internal.h \
	filesystem/namespace_internal.h \
	filesystem/pipe_internal.h \
	filesystem/inode_internal.h \
	fs_journal/journal_internal.h \
	console/console_internal.h \
	$(ROOT_DIR)/user/include/file.h \
	$(ROOT_DIR)/kernel/include/base/error.h
FILE_OBJECT := $(BUILD_DIR)/file.o

NAMESPACE_SOURCE := filesystem/namespace.c
NAMESPACE_HEADERS := filesystem/namespace_internal.h \
	filesystem/file_internal.h \
	filesystem/path_internal.h \
	filesystem/directory_internal.h \
	filesystem/inode_internal.h \
	fs_journal/journal_internal.h \
	$(ROOT_DIR)/user/include/file.h \
	$(ROOT_DIR)/kernel/include/base/error.h
NAMESPACE_OBJECT := $(BUILD_DIR)/namespace.o

PROCESS_IO_SOURCE := process_io/process_io.c
PROCESS_IO_HEADERS := process_io/process_io_internal.h \
	filesystem/file_internal.h \
	filesystem/inode_internal.h \
	$(ROOT_DIR)/kernel/include/api/core/memory.h \
	$(ROOT_DIR)/kernel/include/api/core/sync.h \
	$(ROOT_DIR)/kernel/include/api/io/process_io.h \
	$(ROOT_DIR)/kernel/include/base/error.h
PROCESS_IO_OBJECT := $(BUILD_DIR)/process_io.o

FILE_SYSCALLS_SOURCE := file_syscalls/file_syscalls.c
FILE_SYSCALLS_HEADERS := filesystem/file_internal.h \
	filesystem/namespace_internal.h \
	process_io/process_io_internal.h \
	$(ROOT_DIR)/kernel/include/api/core/process.h \
	$(ROOT_DIR)/kernel/include/api/core/syscall.h \
	$(ROOT_DIR)/kernel/include/api/core/usercopy.h \
	$(ROOT_DIR)/kernel/include/api/io/file_syscalls.h \
	$(ROOT_DIR)/kernel/include/api/io/process_io.h \
	$(ROOT_DIR)/kernel/include/base/error.h \
	$(ROOT_DIR)/user/include/file.h \
	$(ROOT_DIR)/user/include/syscall_ids.h
FILE_SYSCALLS_OBJECT := $(BUILD_DIR)/file_syscalls.o

.PHONY: all io uart console storage block-device buffer-cache fs-journal superblock \
	bitmap inode directory path file-objects process-io file-syscalls clean

all: io

io: uart console storage
	@echo "=== kernel/io production compile checks passed ==="

uart: $(UART_OBJECT)

console: $(CONSOLE_OBJECT)

storage: block-device buffer-cache fs-journal superblock bitmap inode directory path file-objects process-io file-syscalls
	@echo "=== kernel/io storage compile checks passed ==="

block-device: $(BLOCK_OBJECT)

buffer-cache: $(BUFFER_CACHE_OBJECT)

fs-journal: $(JOURNAL_OBJECT)

superblock: $(SUPERBLOCK_OBJECT)

bitmap: $(BITMAP_OBJECT)

inode: $(INODE_OBJECT)

directory: $(DIRECTORY_OBJECT)

path: $(PATH_OBJECT)

file-objects: $(PIPE_OBJECT) $(FILE_OBJECT) $(NAMESPACE_OBJECT)

process-io: $(PROCESS_IO_OBJECT)

file-syscalls: $(FILE_SYSCALLS_OBJECT)

$(BUILD_DIR):
	mkdir -p $@

$(UART_OBJECT): $(UART_SOURCE) $(UART_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(KERNEL_CPPFLAGS) $(KERNEL_CFLAGS) -c -o $@ $<

$(CONSOLE_OBJECT): $(CONSOLE_SOURCE) $(CONSOLE_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(KERNEL_CPPFLAGS) $(KERNEL_CFLAGS) -c -o $@ $<

$(BLOCK_OBJECT): $(BLOCK_SOURCE) $(BLOCK_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(KERNEL_CPPFLAGS) $(KERNEL_CFLAGS) -c -o $@ $<

$(BUFFER_CACHE_OBJECT): $(BUFFER_CACHE_SOURCE) $(BUFFER_CACHE_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(KERNEL_CPPFLAGS) $(KERNEL_CFLAGS) -c -o $@ $<

$(JOURNAL_OBJECT): $(JOURNAL_SOURCE) $(JOURNAL_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(KERNEL_CPPFLAGS) $(KERNEL_CFLAGS) -c -o $@ $<

$(SUPERBLOCK_OBJECT): $(SUPERBLOCK_SOURCE) $(SUPERBLOCK_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(KERNEL_CPPFLAGS) $(KERNEL_CFLAGS) -c -o $@ $<

$(BITMAP_OBJECT): $(BITMAP_SOURCE) $(BITMAP_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(KERNEL_CPPFLAGS) $(KERNEL_CFLAGS) -c -o $@ $<

$(INODE_OBJECT): $(INODE_SOURCE) $(INODE_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(KERNEL_CPPFLAGS) $(KERNEL_CFLAGS) -c -o $@ $<

$(DIRECTORY_OBJECT): $(DIRECTORY_SOURCE) $(DIRECTORY_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(KERNEL_CPPFLAGS) $(KERNEL_CFLAGS) -c -o $@ $<

$(PATH_OBJECT): $(PATH_SOURCE) $(PATH_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(KERNEL_CPPFLAGS) $(KERNEL_CFLAGS) -c -o $@ $<

$(PIPE_OBJECT): $(PIPE_SOURCE) $(PIPE_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(KERNEL_CPPFLAGS) $(KERNEL_CFLAGS) -c -o $@ $<

$(FILE_OBJECT): $(FILE_SOURCE) $(FILE_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(KERNEL_CPPFLAGS) $(KERNEL_CFLAGS) -c -o $@ $<

$(NAMESPACE_OBJECT): $(NAMESPACE_SOURCE) $(NAMESPACE_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(KERNEL_CPPFLAGS) $(KERNEL_CFLAGS) -c -o $@ $<

$(PROCESS_IO_OBJECT): $(PROCESS_IO_SOURCE) $(PROCESS_IO_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(KERNEL_CPPFLAGS) $(KERNEL_CFLAGS) -c -o $@ $<

$(FILE_SYSCALLS_OBJECT): $(FILE_SYSCALLS_SOURCE) $(FILE_SYSCALLS_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(KERNEL_CPPFLAGS) $(KERNEL_CFLAGS) -c -o $@ $<

clean:
	rm -f $(UART_OBJECT) $(CONSOLE_OBJECT) $(BLOCK_OBJECT) \
		$(BUFFER_CACHE_OBJECT) $(JOURNAL_OBJECT) $(SUPERBLOCK_OBJECT) \
		$(BITMAP_OBJECT) $(INODE_OBJECT) $(DIRECTORY_OBJECT) $(PATH_OBJECT) \
		$(PIPE_OBJECT) $(FILE_OBJECT) $(NAMESPACE_OBJECT) $(PROCESS_IO_OBJECT) \
		$(FILE_SYSCALLS_OBJECT)
