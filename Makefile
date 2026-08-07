CC ?= cc

# ============================================================
# MiniRV-OS 顶层 Makefile（A/B 共同维护）
#
# 本文件只包含：
#   1. 合约检查
#   2. 子目录目标转发
#   3. 顶层清理
#
# 复杂构建逻辑放在各自模块的 Makefile 中。
# ============================================================

# ---- 合约检查 ----

CFLAGS_CONTRACTS := -std=c11 -Wall -Wextra -Werror -fsyntax-only

.PHONY: check-contracts
check-contracts:
	$(CC) $(CFLAGS_CONTRACTS) tests/contracts/header_compile_test.c

# ---- 内核构建（编译检查，完整链接需要 A 的 boot/ 和 kernel/core/） ----

.PHONY: kernel
kernel:
	@echo "kernel build requires Member A's boot/ and kernel/core/"
	@echo "Available test targets:"
	@echo "  make test-io                  - Host unit tests (UART/Console)"
	@echo "  make test-qemu-console-poll   - QEMU polling smoke test"

# ---- 正常 QEMU 运行（需要 A 的 boot/ 和 kernel/core/） ----

.PHONY: qemu
qemu:
	@echo "qemu requires Member A's boot/ and kernel/core/"

# ---- 用户运行时与程序 ----

.PHONY: user test-user-runtime test-user-shell-parser test-user-artifacts

user:
	$(MAKE) -C user programs

test-user-runtime:
	$(MAKE) -C tests/host user-runtime

test-user-shell-parser:
	$(MAKE) -C tests/host user-shell-parser

test-user-artifacts: fs-image
	python3 tests/acceptance/verify_user_artifacts.py \
		--image fs.img --user-dir build/user

# ---- Host 单元测试（转发到 tests/host/） ----

.PHONY: test-console test-uart test-usercopy test-buffer-cache test-bitmap test-io

test-console:
	$(MAKE) -C tests/host console

test-uart:
	$(MAKE) -C tests/host uart

test-usercopy:
	$(MAKE) -C tests/host usercopy

test-buffer-cache:
	$(MAKE) -C tests/host buffer-cache

test-bitmap:
	$(MAKE) -C tests/host bitmap

test-io:
	$(MAKE) -C tests/host io

# ---- kernel/io 存储模块编译检查（转发到 kernel/io/） ----

.PHONY: check-block-device check-buffer-cache check-superblock check-bitmap check-storage

check-block-device:
	$(MAKE) -C kernel/io block-device

check-buffer-cache:
	$(MAKE) -C kernel/io buffer-cache

check-superblock:
	$(MAKE) -C kernel/io superblock

check-bitmap:
	$(MAKE) -C kernel/io bitmap

check-storage:
	$(MAKE) -C kernel/io storage

# ---- QEMU 轮询冒烟测试（转发到 tests/qemu/） ----

.PHONY: test-qemu-console-poll
test-qemu-console-poll:
	$(MAKE) -C tests/qemu test

.PHONY: test-qemu-block-device
test-qemu-block-device:
	$(MAKE) -C tests/qemu test-block-device

# ---- 全部可用测试 ----

.PHONY: test test-fs

test: test-fs

test-fs:
	$(MAKE) -C tests/integration test

.PHONY: qemu-test
qemu-test:
	@$(MAKE) --no-print-directory -s -C tests/integration qemu-test

.PHONY: test-all
test-all: check-contracts test-io test-mkfs
	@echo "=== All available tests passed ==="

# ---- 清理 ----

.PHONY: clean clean-test

clean:
	$(MAKE) -C user clean
	$(MAKE) -C kernel/io clean
	$(MAKE) -C tests/host clean
	$(MAKE) -C tests/qemu clean
	$(MAKE) -C tests/integration clean
	$(MAKE) -C mkfs clean
	rm -rf build/

clean-test:
	$(MAKE) -C tests/host clean
	$(MAKE) -C tests/qemu clean
	$(MAKE) -C tests/integration clean
	rm -rf build/

# ---- mkfs 与文件系统镜像（转发到 mkfs/） ----

.PHONY: mkfs fs-image fs-image-empty test-mkfs

USER_FS_FILES := \
	/init=../build/user/init.elf \
	/sh=../build/user/sh.elf \
	/echo=../build/user/echo.elf \
	/cat=../build/user/cat.elf \
	/mkdir=../build/user/mkdir.elf \
	/rm=../build/user/rm.elf

mkfs:
	$(MAKE) -C mkfs all

fs-image: user
	$(MAKE) -C mkfs fs-image FS_FILES="$(USER_FS_FILES)"

# 文件系统底层测试使用无预装程序的确定性空镜像。
fs-image-empty:
	$(MAKE) -C mkfs fs-image FS_FILES=

test-mkfs: mkfs
	$(MAKE) -C tests/host mkfs
