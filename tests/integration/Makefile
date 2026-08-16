RISCV_CC ?= riscv64-unknown-elf-gcc
QEMU ?= qemu-system-riscv64
PYTHON ?= python3

ROOT_DIR := ../..
BUILD_DIR := $(ROOT_DIR)/build/integration
FS_IMAGE := $(ROOT_DIR)/fs.img
SMALL_IMAGE := $(BUILD_DIR)/fs-small.img
MKFS := $(ROOT_DIR)/build/mkfs

STANDARD_ELF := $(BUILD_DIR)/stage1-standard.elf
PERSISTENCE_ELF := $(BUILD_DIR)/stage1-persistence.elf
EXHAUSTION_ELF := $(BUILD_DIR)/stage1-exhaustion.elf

RISCV_ARCH_FLAGS := -march=rv64imac_zicsr_zifencei -mabi=lp64 \
	-mcmodel=medany -mno-relax

COMMON_CFLAGS := -std=c11 -Wall -Wextra -Werror \
	-I$(ROOT_DIR) \
	-DMINIRV_JOURNAL_TEST_BYPASS \
	-include $(ROOT_DIR)/tests/qemu/stubs/kernel_stubs.h \
	$(RISCV_ARCH_FLAGS) \
	-ffreestanding \
	-nostdlib \
	-fno-builtin

COMMON_ASFLAGS := -I$(ROOT_DIR) \
	$(RISCV_ARCH_FLAGS) \
	-ffreestanding \
	-nostdlib

COMMON_HEADERS := $(ROOT_DIR)/tests/qemu/stubs/kernel_stubs.h \
	$(ROOT_DIR)/kernel/include/api/core/sync.h \
	$(ROOT_DIR)/kernel/io/filesystem/fs_format.h

COMMON_OBJECTS := $(BUILD_DIR)/start.o \
	$(BUILD_DIR)/kernel_stubs.o \
	$(BUILD_DIR)/uart.o \
	$(BUILD_DIR)/console.o \
	$(BUILD_DIR)/virtio_blk.o \
	$(BUILD_DIR)/buffer_cache.o \
	$(BUILD_DIR)/journal.o \
	$(BUILD_DIR)/superblock.o \
	$(BUILD_DIR)/bitmap.o \
	$(BUILD_DIR)/inode.o \
	$(BUILD_DIR)/directory.o \
	$(BUILD_DIR)/path.o \
	$(BUILD_DIR)/pipe.o \
	$(BUILD_DIR)/file.o \
	$(BUILD_DIR)/namespace.o \
	$(BUILD_DIR)/process_io.o \
	$(BUILD_DIR)/file_syscalls.o

.PHONY: test qemu-test test-stage1 test-init test-cache test-bitmap \
	test-persistence test-errors test-exhaustion images clean

test: test-stage1 test-exhaustion test-persistence
	@echo "=== Stage 1 integration tests passed ==="

qemu-test: images $(STANDARD_ELF)
	$(PYTHON) run_phase1_acceptance.py \
		--kernel $(STANDARD_ELF) \
		--image $(FS_IMAGE) \
		--qemu-path "$(QEMU)" \
		--timeout 15

test-init test-cache test-bitmap: test-stage1

test-errors: test-stage1 test-exhaustion

test-stage1: images $(STANDARD_ELF)
	$(PYTHON) run_stage1_tests.py \
		--kernel $(STANDARD_ELF) \
		--image $(FS_IMAGE) \
		--mode standard \
		--qemu-path "$(QEMU)" \
		--timeout 15

test-exhaustion: $(SMALL_IMAGE) $(EXHAUSTION_ELF)
	$(PYTHON) run_stage1_tests.py \
		--kernel $(EXHAUSTION_ELF) \
		--image $(SMALL_IMAGE) \
		--mode exhaustion \
		--qemu-path "$(QEMU)" \
		--timeout 15

test-persistence: images $(PERSISTENCE_ELF)
	$(PYTHON) run_persistence_test.py \
		--kernel $(PERSISTENCE_ELF) \
		--image $(FS_IMAGE) \
		--qemu-path "$(QEMU)" \
		--timeout 15

images:
	$(MAKE) -C $(ROOT_DIR) fs-image-empty >/dev/null

$(SMALL_IMAGE): $(MKFS) | $(BUILD_DIR)
	$(MKFS) $@ 32

$(MKFS):
	$(MAKE) -C $(ROOT_DIR) mkfs

$(STANDARD_ELF): $(COMMON_OBJECTS) $(BUILD_DIR)/stage1-standard.o
	$(RISCV_CC) $(COMMON_CFLAGS) -T test-kernel.ld -nostdlib -o $@ $^

$(PERSISTENCE_ELF): $(COMMON_OBJECTS) $(BUILD_DIR)/stage1-persistence.o
	$(RISCV_CC) $(COMMON_CFLAGS) -T test-kernel.ld -nostdlib -o $@ $^

$(EXHAUSTION_ELF): $(COMMON_OBJECTS) $(BUILD_DIR)/stage1-exhaustion.o
	$(RISCV_CC) $(COMMON_CFLAGS) -T test-kernel.ld -nostdlib -o $@ $^

$(BUILD_DIR):
	mkdir -p $@

$(BUILD_DIR)/start.o: start.S | $(BUILD_DIR)
	$(RISCV_CC) $(COMMON_ASFLAGS) -c -o $@ $<

$(BUILD_DIR)/kernel_stubs.o: $(ROOT_DIR)/tests/qemu/stubs/kernel_stubs.c \
		$(COMMON_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(COMMON_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/stage1-standard.o: $(ROOT_DIR)/kernel/test/stage1_integration_test.c \
		$(COMMON_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(COMMON_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/stage1-persistence.o: $(ROOT_DIR)/kernel/test/stage1_integration_test.c \
		$(COMMON_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(COMMON_CFLAGS) -DMINIRV_STAGE1_PERSISTENCE_TEST -c -o $@ $<

$(BUILD_DIR)/stage1-exhaustion.o: $(ROOT_DIR)/kernel/test/stage1_integration_test.c \
		$(COMMON_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(COMMON_CFLAGS) -DMINIRV_STAGE1_EXHAUSTION_TEST -c -o $@ $<

$(BUILD_DIR)/uart.o: $(ROOT_DIR)/kernel/io/uart/uart.c $(COMMON_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(COMMON_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/console.o: $(ROOT_DIR)/kernel/io/console/console.c $(COMMON_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(COMMON_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/virtio_blk.o: $(ROOT_DIR)/kernel/io/block/virtio_blk.c $(COMMON_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(COMMON_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/buffer_cache.o: $(ROOT_DIR)/kernel/io/buffer_cache/buffer_cache.c \
		$(COMMON_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(COMMON_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/journal.o: $(ROOT_DIR)/kernel/io/fs_journal/journal.c \
		$(COMMON_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(COMMON_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/superblock.o: $(ROOT_DIR)/kernel/io/filesystem/superblock.c \
		$(COMMON_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(COMMON_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/bitmap.o: $(ROOT_DIR)/kernel/io/filesystem/bitmap.c \
		$(COMMON_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(COMMON_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/inode.o: $(ROOT_DIR)/kernel/io/filesystem/inode.c \
		$(COMMON_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(COMMON_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/directory.o: $(ROOT_DIR)/kernel/io/filesystem/directory.c \
		$(COMMON_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(COMMON_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/path.o: $(ROOT_DIR)/kernel/io/filesystem/path.c \
		$(COMMON_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(COMMON_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/pipe.o: $(ROOT_DIR)/kernel/io/filesystem/pipe.c \
		$(COMMON_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(COMMON_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/file.o: $(ROOT_DIR)/kernel/io/filesystem/file.c \
		$(COMMON_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(COMMON_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/namespace.o: $(ROOT_DIR)/kernel/io/filesystem/namespace.c \
		$(COMMON_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(COMMON_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/process_io.o: $(ROOT_DIR)/kernel/io/process_io/process_io.c \
		$(COMMON_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(COMMON_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/file_syscalls.o: $(ROOT_DIR)/kernel/io/file_syscalls/file_syscalls.c \
		$(COMMON_HEADERS) | $(BUILD_DIR)
	$(RISCV_CC) $(COMMON_CFLAGS) -c -o $@ $<

clean:
	rm -rf $(BUILD_DIR)
	rm -rf __pycache__
