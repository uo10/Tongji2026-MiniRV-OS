TOOLCHAIN_PREFIX ?= riscv-none-elf-

CC := $(TOOLCHAIN_PREFIX)gcc
NM := $(TOOLCHAIN_PREFIX)nm
READELF := $(TOOLCHAIN_PREFIX)readelf
QEMU ?= qemu-system-riscv64
POWERSHELL ?= powershell.exe

BUILD_DIR := build
PRODUCTION_ELF := $(BUILD_DIR)/minirv-boot.elf
SMOKE_ELF := $(BUILD_DIR)/boot-smoke.elf
NEGATIVE_ELF := $(BUILD_DIR)/boot-negative.elf

ARCH_FLAGS := -march=rv64imac_zicsr_zifencei -mabi=lp64 \
	-mcmodel=medany -mno-relax
COMMON_FLAGS := $(ARCH_FLAGS) -ffreestanding -fno-common -fno-pie \
	-fno-stack-protector -fno-asynchronous-unwind-tables \
	-ffunction-sections -fdata-sections -Wall -Wextra -Werror
CFLAGS := $(COMMON_FLAGS) -std=c11
ASFLAGS := $(COMMON_FLAGS)
LDFLAGS := $(ARCH_FLAGS) -nostdlib -nostartfiles -static -no-pie \
	-Wl,--build-id=none -Wl,--gc-sections -T linker.ld

.PHONY: all test

all: $(PRODUCTION_ELF)

test: $(PRODUCTION_ELF) $(SMOKE_ELF) $(NEGATIVE_ELF)
	$(POWERSHELL) -NoProfile -ExecutionPolicy Bypass \
		-File tests/run_boot_tests.ps1 \
		-ReadElf "$(READELF)" \
		-Nm "$(NM)" \
		-Qemu "$(QEMU)" \
		-ProductionElf "$(PRODUCTION_ELF)" \
		-SmokeElf "$(SMOKE_ELF)" \
		-NegativeElf "$(NEGATIVE_ELF)"

$(BUILD_DIR):
	$(POWERSHELL) -NoProfile -Command \
		"New-Item -ItemType Directory -Force -Path '$(BUILD_DIR)' | Out-Null"

$(BUILD_DIR)/entry.o: entry.S include/boot_config.h | $(BUILD_DIR)
	$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/kernel_main.o: kernel_main.c include/boot_config.h \
		../kernel/core/arch/riscv/csr.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/boot_smoke.o: tests/boot_smoke.c include/boot_config.h \
		../kernel/core/arch/riscv/csr.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_BOOT_TEST_HARTS=4 -c $< -o $@

$(BUILD_DIR)/boot_negative.o: tests/boot_smoke.c include/boot_config.h \
		../kernel/core/arch/riscv/csr.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_BOOT_TEST_HARTS=4 \
		-DMINIRV_BOOT_TEST_FORCE_FAILURE -c $< -o $@

$(PRODUCTION_ELF): $(BUILD_DIR)/entry.o $(BUILD_DIR)/kernel_main.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/kernel_main.o -o $@

$(SMOKE_ELF): $(BUILD_DIR)/entry.o $(BUILD_DIR)/boot_smoke.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/boot_smoke.o -o $@

$(NEGATIVE_ELF): $(BUILD_DIR)/entry.o $(BUILD_DIR)/boot_negative.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/boot_negative.o -o $@
