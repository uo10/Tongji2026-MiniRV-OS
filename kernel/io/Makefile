# kernel/io 模块构建检查。
#
# 顶层 Makefile 只负责转发；本文件维护块设备和文件系统子模块的
# RISC-V freestanding 编译参数、依赖关系与构建产物。

RISCV_CC ?= riscv64-unknown-elf-gcc

ROOT_DIR := ../..
BUILD_DIR ?= $(ROOT_DIR)/build/io

KERNEL_CPPFLAGS := -I$(ROOT_DIR) -I$(ROOT_DIR)/kernel/include
KERNEL_CFLAGS := -std=c11 -Wall -Wextra -Werror \
	-mcmodel=medany \
	-ffreestanding \
	-nostdlib \
	-fno-builtin

BLOCK_SOURCE := block/virtio_blk.c
BLOCK_HEADERS := block/virtio_blk_internal.h \
	$(ROOT_DIR)/kernel/include/api/io/storage.h \
	$(ROOT_DIR)/kernel/include/base/error.h \
	filesystem/fs_format.h
BLOCK_OBJECT := $(BUILD_DIR)/virtio_blk.o

SUPERBLOCK_SOURCE := filesystem/superblock.c
SUPERBLOCK_HEADERS := filesystem/superblock_internal.h \
	filesystem/fs_format.h \
	$(ROOT_DIR)/kernel/include/api/io/storage.h \
	$(ROOT_DIR)/kernel/include/base/error.h
SUPERBLOCK_OBJECT := $(BUILD_DIR)/superblock.o

.PHONY: all storage block-device superblock clean

all: storage

storage: block-device superblock
	@echo "=== kernel/io storage compile checks passed ==="

block-device: $(BLOCK_OBJECT)

superblock: $(SUPERBLOCK_OBJECT)

$(BUILD_DIR):
	mkdir -p $@

$(BLOCK_OBJECT): $(BLOCK_SOURCE) $(BLOCK_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(KERNEL_CPPFLAGS) $(KERNEL_CFLAGS) -c -o $@ $<

$(SUPERBLOCK_OBJECT): $(SUPERBLOCK_SOURCE) $(SUPERBLOCK_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(KERNEL_CPPFLAGS) $(KERNEL_CFLAGS) -c -o $@ $<

clean:
	rm -f $(BLOCK_OBJECT) $(SUPERBLOCK_OBJECT)
