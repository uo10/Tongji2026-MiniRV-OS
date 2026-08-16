# tests/qemu/Makefile — QEMU 轮询冒烟测试构建（B 维护）
#
# 使用 RISC-V 交叉编译器构建专用测试内核，
# 启动 QEMU 并通过 Python 脚本自动验证 UART→Console polling 链路。
#
# 此测试不依赖：
#   - 成员 A 的 boot/ 和 kernel/core/
#   - Trap / PLIC / 用户进程 / 文件系统 / Shell
#
# 测试使用本目录下的最小启动代码和桩实现。

RISCV_CC      ?= riscv64-unknown-elf-gcc
QEMU          ?= qemu-system-riscv64
PYTHON        ?= python3
BUILD_DIR     := ../../build
TEST_KERNEL_ELF := $(BUILD_DIR)/test-kernel.elf
BLOCK_TEST_KERNEL_ELF := $(BUILD_DIR)/block-device-test.elf
FS_IMAGE := ../../fs.img

RISCV_ARCH_FLAGS := -march=rv64imac_zicsr_zifencei -mabi=lp64 \
	-mcmodel=medany -mno-relax

# RISC-V C 文件编译标志
# 注意：不定义 MINIRV_TEST（使用真实 MMIO 访问）
TEST_CFLAGS := -std=c11 -Wall -Wextra -Werror \
               -DMINIRV_CONSOLE_POLL_TEST \
               -I ../.. \
               -include stubs/kernel_stubs.h \
               $(RISCV_ARCH_FLAGS) \
               -ffreestanding \
               -nostdlib \
               -fno-builtin

# RISC-V 汇编编译标志（不含 -include 和 -std=c11）
TEST_ASFLAGS := -DMINIRV_CONSOLE_POLL_TEST \
                -I ../.. \
                $(RISCV_ARCH_FLAGS) \
                -ffreestanding \
                -nostdlib

BLOCK_TEST_CFLAGS := -std=c11 -Wall -Wextra -Werror \
	-DMINIRV_BLOCK_DEVICE_TEST \
	-DMINIRV_JOURNAL_TEST_BYPASS \
	-I ../.. \
	-include stubs/kernel_stubs.h \
	$(RISCV_ARCH_FLAGS) \
	-ffreestanding \
	-nostdlib \
	-fno-builtin

BLOCK_TEST_ASFLAGS := -DMINIRV_BLOCK_DEVICE_TEST \
	-I ../.. \
	$(RISCV_ARCH_FLAGS) \
	-ffreestanding \
	-nostdlib

# 测试内核对象文件
TEST_OBJS := $(BUILD_DIR)/start.o \
             $(BUILD_DIR)/kernel_stubs.o \
             $(BUILD_DIR)/console_poll_test.o \
             $(BUILD_DIR)/uart.o \
             $(BUILD_DIR)/console.o

BLOCK_TEST_OBJS := $(BUILD_DIR)/block-test-start.o \
	$(BUILD_DIR)/block-test-kernel-stubs.o \
	$(BUILD_DIR)/block-device-test.o \
	$(BUILD_DIR)/block-test-virtio-blk.o \
	$(BUILD_DIR)/block-test-buffer-cache.o \
	$(BUILD_DIR)/block-test-journal.o \
	$(BUILD_DIR)/block-test-superblock.o \
	$(BUILD_DIR)/block-test-bitmap.o

.PHONY: test test-block-device block-image clean

# ---- 顶层入口：构建 + 运行 ----
test: $(TEST_KERNEL_ELF)
	@echo "=== Starting QEMU Console Polling Smoke Test ==="
	$(PYTHON) ../../scripts/test_console_poll.py \
		--kernel $(TEST_KERNEL_ELF) --qemu-path "$(QEMU)" --timeout 10

test-block-device: block-image $(BLOCK_TEST_KERNEL_ELF)
	@echo "=== Starting QEMU Legacy VirtIO Block Test ==="
	$(PYTHON) ../../scripts/test_block_device.py \
		--kernel $(BLOCK_TEST_KERNEL_ELF) \
		--image $(FS_IMAGE) \
		--qemu-path "$(QEMU)" \
		--timeout 10

block-image:
	$(MAKE) -C ../.. fs-image-empty

# ---- 链接测试内核 ----
$(TEST_KERNEL_ELF): $(TEST_OBJS)
	$(RISCV_CC) $(TEST_CFLAGS) -T test-kernel.ld -nostdlib -o $@ $^

$(BLOCK_TEST_KERNEL_ELF): $(BLOCK_TEST_OBJS)
	$(RISCV_CC) $(BLOCK_TEST_CFLAGS) -T test-kernel.ld -nostdlib -o $@ $^

# ---- RISC-V 汇编 ----
$(BUILD_DIR)/start.o: start.S
	@mkdir -p $(BUILD_DIR)
	$(RISCV_CC) $(TEST_ASFLAGS) -c -o $@ $<

$(BUILD_DIR)/block-test-start.o: start.S block_device_test.h
	@mkdir -p $(BUILD_DIR)
	$(RISCV_CC) $(BLOCK_TEST_ASFLAGS) -c -o $@ $<

# ---- 测试桩 ----
$(BUILD_DIR)/kernel_stubs.o: stubs/kernel_stubs.c
	@mkdir -p $(BUILD_DIR)
	$(RISCV_CC) $(TEST_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/block-test-kernel-stubs.o: stubs/kernel_stubs.c stubs/kernel_stubs.h
	@mkdir -p $(BUILD_DIR)
	$(RISCV_CC) $(BLOCK_TEST_CFLAGS) -c -o $@ $<

# ---- 测试入口 ----
$(BUILD_DIR)/console_poll_test.o: console_poll_test.c
	@mkdir -p $(BUILD_DIR)
	$(RISCV_CC) $(TEST_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/block-device-test.o: block_device_test.c block_device_test.h
	@mkdir -p $(BUILD_DIR)
	$(RISCV_CC) $(BLOCK_TEST_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/block-test-virtio-blk.o: ../../kernel/io/block/virtio_blk.c \
		../../kernel/io/block/virtio_blk_internal.h \
		../../kernel/include/api/io/storage.h
	@mkdir -p $(BUILD_DIR)
	$(RISCV_CC) $(BLOCK_TEST_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/block-test-buffer-cache.o: ../../kernel/io/buffer_cache/buffer_cache.c \
		../../kernel/io/buffer_cache/buffer_cache_internal.h \
		../../kernel/io/filesystem/fs_format.h \
		../../kernel/include/api/core/sync.h \
		../../kernel/include/api/io/storage.h \
		../../kernel/include/base/error.h
	@mkdir -p $(BUILD_DIR)
	$(RISCV_CC) $(BLOCK_TEST_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/block-test-journal.o: ../../kernel/io/fs_journal/journal.c \
		../../kernel/io/fs_journal/journal_internal.h \
		../../kernel/io/buffer_cache/buffer_cache_internal.h
	@mkdir -p $(BUILD_DIR)
	$(RISCV_CC) $(BLOCK_TEST_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/block-test-superblock.o: ../../kernel/io/filesystem/superblock.c \
		../../kernel/io/filesystem/superblock_internal.h \
		../../kernel/io/filesystem/bitmap_internal.h \
		../../kernel/io/filesystem/fs_format.h \
		../../kernel/io/buffer_cache/buffer_cache_internal.h
	@mkdir -p $(BUILD_DIR)
	$(RISCV_CC) $(BLOCK_TEST_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/block-test-bitmap.o: ../../kernel/io/filesystem/bitmap.c \
		../../kernel/io/filesystem/bitmap_internal.h \
		../../kernel/io/filesystem/superblock_internal.h \
		../../kernel/io/filesystem/fs_format.h \
		../../kernel/io/buffer_cache/buffer_cache_internal.h \
		../../kernel/include/base/error.h
	@mkdir -p $(BUILD_DIR)
	$(RISCV_CC) $(BLOCK_TEST_CFLAGS) -c -o $@ $<

# ---- UART 生产代码（真实 MMIO，非 mock） ----
$(BUILD_DIR)/uart.o: ../../kernel/io/uart/uart.c
	@mkdir -p $(BUILD_DIR)
	$(RISCV_CC) $(TEST_CFLAGS) -c -o $@ $<

# ---- Console 生产代码 ----
$(BUILD_DIR)/console.o: ../../kernel/io/console/console.c
	@mkdir -p $(BUILD_DIR)
	$(RISCV_CC) $(TEST_CFLAGS) -c -o $@ $<

# ---- 清理 ----
clean:
	rm -rf $(BUILD_DIR)
