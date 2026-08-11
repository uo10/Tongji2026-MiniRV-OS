HOST_CC ?= cc

ROOT_DIR := ..
BUILD_DIR ?= $(ROOT_DIR)/build
MKFS_BINARY := $(BUILD_DIR)/mkfs
FS_IMAGE ?= $(ROOT_DIR)/fs.img
FS_TOTAL_BLOCKS ?= 4096
FS_FILES ?=

MKFS_SOURCE := mkfs.c
FS_FORMAT_HEADER := $(ROOT_DIR)/kernel/io/filesystem/fs_format.h
BASE_HEADERS := $(ROOT_DIR)/kernel/include/base/types.h \
	$(ROOT_DIR)/kernel/include/base/constants.h

HOST_CPPFLAGS := -I$(ROOT_DIR) -D_POSIX_C_SOURCE=200809L
HOST_CFLAGS := -std=c11 -Wall -Wextra -Werror -g

.PHONY: all fs-image clean

all: $(MKFS_BINARY)

$(BUILD_DIR):
	mkdir -p $@

$(MKFS_BINARY): $(MKFS_SOURCE) $(FS_FORMAT_HEADER) $(BASE_HEADERS) | $(BUILD_DIR)
	$(HOST_CC) $(HOST_CPPFLAGS) $(HOST_CFLAGS) -o $@ $(MKFS_SOURCE)

# 始终重新生成，以便 FS_TOTAL_BLOCKS 或 FS_IMAGE 改变时不会复用旧镜像。
fs-image: $(MKFS_BINARY)
	MSYS2_ARG_CONV_EXCL='*' \
		$(MKFS_BINARY) $(FS_IMAGE) $(FS_TOTAL_BLOCKS) $(FS_FILES)

clean:
	rm -f $(MKFS_BINARY) $(FS_IMAGE)
