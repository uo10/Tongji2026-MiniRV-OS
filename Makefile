HOST_CC ?= cc
TOOLCHAIN_PREFIX ?= riscv64-unknown-elf-
RISCV_CC ?= $(TOOLCHAIN_PREFIX)gcc
RISCV_NM ?= $(TOOLCHAIN_PREFIX)nm
QEMU ?= qemu-system-riscv64
PYTHON ?= python3
KERNEL_ELF ?= boot/build/minirv-boot.elf
FS_IMAGE ?= fs.img
CPUS ?= 1
MEMORY ?= 128M
SYSTEM_TEST_TIMEOUT ?= 20
REGRESSION_ROUND ?= manual

ifneq ($(strip $(WSL_DISTRO_NAME)),)
WSL_CORE_TOOL_DIR := $(shell wslpath -m "$(CURDIR)/boot/tests/wsl-tools")
CORE_TEST_POWERSHELL ?= bash $(CURDIR)/boot/tests/wsl-tools/run-windows-powershell.sh
CORE_TEST_NM ?= $(WSL_CORE_TOOL_DIR)/riscv64-unknown-elf-nm.cmd
CORE_TEST_READELF ?= $(WSL_CORE_TOOL_DIR)/riscv64-unknown-elf-readelf.cmd
CORE_TEST_QEMU ?= C:/Windows/System32/wsl.exe
else
CORE_TEST_POWERSHELL ?= powershell.exe
CORE_TEST_NM ?= $(RISCV_NM)
CORE_TEST_READELF ?= $(TOOLCHAIN_PREFIX)readelf
CORE_TEST_QEMU ?= $(QEMU)
endif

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

.PHONY: check-contracts check-integration
check-contracts:
	$(HOST_CC) $(CFLAGS_CONTRACTS) tests/contracts/header_compile_test.c

check-integration: check-contracts kernel
	$(PYTHON) tests/contracts/run_runtime_integration_checks.py \
		--nm "$(RISCV_NM)" \
		--core-elf "$(KERNEL_ELF)" \
		--io-object-directory "build/io"

# ---- A/B 内核组件构建 ----

.PHONY: kernel kernel-core kernel-io
kernel: kernel-core
	@echo "=== A/B production kernel built: $(KERNEL_ELF) ==="

kernel-core: kernel-io
	$(MAKE) -C boot all TOOLCHAIN_PREFIX="$(TOOLCHAIN_PREFIX)" \
		PRODUCTION_ELF="$(abspath $(KERNEL_ELF))" \
		IO_BUILD_DIR="$(abspath build/io)"

kernel-io:
	$(MAKE) -C kernel/io all RISCV_CC="$(RISCV_CC)"

# ---- 正常 QEMU 运行 ----

.PHONY: qemu test-system-integration
qemu: kernel fs-image
	$(MAKE) -C boot qemu TOOLCHAIN_PREFIX="$(TOOLCHAIN_PREFIX)" \
		QEMU="$(QEMU)" \
		PRODUCTION_ELF="$(abspath $(KERNEL_ELF))" \
		FS_IMAGE="$(abspath $(FS_IMAGE))" \
		CPUS="$(CPUS)" MEMORY="$(MEMORY)"

test-system-integration: kernel fs-image
	$(MAKE) -C boot test-system-integration \
		TOOLCHAIN_PREFIX="$(TOOLCHAIN_PREFIX)" \
		QEMU="$(QEMU)" PYTHON="$(PYTHON)" \
		PRODUCTION_ELF="$(abspath $(KERNEL_ELF))" \
		FS_IMAGE="$(abspath $(FS_IMAGE))" \
		CPUS="$(CPUS)" MEMORY="$(MEMORY)" \
		SYSTEM_TEST_TIMEOUT="$(SYSTEM_TEST_TIMEOUT)" \
		REGRESSION_ROUND="$(REGRESSION_ROUND)"

# ---- 用户运行时与程序 ----

.PHONY: user test-user-runtime test-user-syscall test-user-ls test-user-shell-parser test-user-artifacts

user:
	$(MAKE) -C user programs RISCV_PREFIX="$(TOOLCHAIN_PREFIX)"

test-user-runtime:
	$(MAKE) -C tests/host user-runtime CC="$(HOST_CC)"

test-user-syscall:
	$(MAKE) -C tests/host user-syscall CC="$(HOST_CC)"

test-user-ls:
	$(MAKE) -C tests/host user-ls CC="$(HOST_CC)"

test-user-shell-parser:
	$(MAKE) -C tests/host user-shell-parser CC="$(HOST_CC)"

test-user-artifacts: fs-image
	$(PYTHON) tests/acceptance/verify_user_artifacts.py \
		--image "$(FS_IMAGE)" --user-dir build/user \
		--tool-prefix "$(TOOLCHAIN_PREFIX)"

# ---- Host 单元测试（转发到 tests/host/） ----

.PHONY: test-console test-uart test-usercopy test-buffer-cache test-bitmap test-io

test-console:
	$(MAKE) -C tests/host console CC="$(HOST_CC)"

test-uart:
	$(MAKE) -C tests/host uart CC="$(HOST_CC)"

test-usercopy:
	$(MAKE) -C tests/host usercopy CC="$(HOST_CC)"

test-buffer-cache:
	$(MAKE) -C tests/host buffer-cache CC="$(HOST_CC)"

test-bitmap:
	$(MAKE) -C tests/host bitmap CC="$(HOST_CC)"

test-io:
	$(MAKE) -C tests/host io CC="$(HOST_CC)"

# ---- kernel/io 存储模块编译检查（转发到 kernel/io/） ----

.PHONY: check-block-device check-buffer-cache check-superblock check-bitmap check-storage

check-block-device:
	$(MAKE) -C kernel/io block-device RISCV_CC="$(RISCV_CC)"

check-buffer-cache:
	$(MAKE) -C kernel/io buffer-cache RISCV_CC="$(RISCV_CC)"

check-superblock:
	$(MAKE) -C kernel/io superblock RISCV_CC="$(RISCV_CC)"

check-bitmap:
	$(MAKE) -C kernel/io bitmap RISCV_CC="$(RISCV_CC)"

check-storage:
	$(MAKE) -C kernel/io storage RISCV_CC="$(RISCV_CC)"

# ---- QEMU 轮询冒烟测试（转发到 tests/qemu/） ----

.PHONY: test-qemu-console-poll
test-qemu-console-poll:
	$(MAKE) -C tests/qemu test RISCV_CC="$(RISCV_CC)" \
		QEMU="$(QEMU)" PYTHON="$(PYTHON)"

.PHONY: test-qemu-block-device
test-qemu-block-device:
	$(MAKE) -C tests/qemu test-block-device RISCV_CC="$(RISCV_CC)" \
		QEMU="$(QEMU)" PYTHON="$(PYTHON)"

# ---- A/B 测试入口 ----

.PHONY: test test-all test-core test-b test-fs

test: test-all

test-core:
	$(MAKE) -C boot test TOOLCHAIN_PREFIX="$(TOOLCHAIN_PREFIX)" \
		CC="$(RISCV_CC)" NM="$(CORE_TEST_NM)" \
		READELF="$(CORE_TEST_READELF)" QEMU="$(CORE_TEST_QEMU)" \
		POWERSHELL="$(CORE_TEST_POWERSHELL)"

test-b: test-io test-user-runtime test-user-syscall test-user-ls \
		test-user-shell-parser test-mkfs \
		test-user-artifacts test-fs
	@echo "=== B device, filesystem, and user regressions passed ==="

test-fs:
	$(MAKE) -C tests/integration test \
		RISCV_CC="$(RISCV_CC)" QEMU="$(QEMU)" PYTHON="$(PYTHON)"

.PHONY: qemu-test
qemu-test:
	@$(MAKE) --no-print-directory -s -C tests/integration qemu-test \
		RISCV_CC="$(RISCV_CC)" QEMU="$(QEMU)" PYTHON="$(PYTHON)"

test-all: check-integration test-core test-b
	@echo "=== All A/B integration baseline tests passed ==="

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
	/rm=../build/user/rm.elf \
	/ls=../build/user/ls.elf

mkfs:
	$(MAKE) -C mkfs all HOST_CC="$(HOST_CC)"

fs-image: user
	$(MAKE) -C mkfs fs-image FS_IMAGE="$(abspath $(FS_IMAGE))" \
		FS_FILES="$(USER_FS_FILES)"

# 文件系统底层测试使用无预装程序的确定性空镜像。
fs-image-empty:
	$(MAKE) -C mkfs fs-image FS_IMAGE="$(abspath $(FS_IMAGE))" FS_FILES=

test-mkfs: mkfs
	$(MAKE) -C tests/host mkfs CC="$(HOST_CC)"
