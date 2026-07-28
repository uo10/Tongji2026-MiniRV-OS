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
MEMORY_SMOKE_ELF := $(BUILD_DIR)/memory-smoke.elf
MEMORY_NEGATIVE_ELF := $(BUILD_DIR)/memory-negative.elf
MEMORY_DOUBLE_FREE_ELF := $(BUILD_DIR)/memory-double-free.elf
VM_SMOKE_ELF := $(BUILD_DIR)/vm-smoke.elf
VM_NEGATIVE_ELF := $(BUILD_DIR)/vm-negative.elf

ARCH_FLAGS := -march=rv64imac_zicsr_zifencei -mabi=lp64 \
	-mcmodel=medany -mno-relax
COMMON_FLAGS := $(ARCH_FLAGS) -ffreestanding -fno-common -fno-pie \
	-fno-stack-protector -fno-asynchronous-unwind-tables \
	-fno-builtin -ffunction-sections -fdata-sections \
	-Wall -Wextra -Werror
CFLAGS := $(COMMON_FLAGS) -std=c11
ASFLAGS := $(COMMON_FLAGS)
LDFLAGS := $(ARCH_FLAGS) -nostdlib -nostartfiles -static -no-pie \
	-Wl,--build-id=none -Wl,--gc-sections -T linker.ld

.PHONY: all test test-boot test-memory test-vm

all: $(PRODUCTION_ELF)

test: test-boot test-memory test-vm

test-boot: $(PRODUCTION_ELF) $(SMOKE_ELF) $(NEGATIVE_ELF)
	$(POWERSHELL) -NoProfile -ExecutionPolicy Bypass \
		-File tests/run_boot_tests.ps1 \
		-ReadElf "$(READELF)" \
		-Nm "$(NM)" \
		-Qemu "$(QEMU)" \
		-ProductionElf "$(PRODUCTION_ELF)" \
		-SmokeElf "$(SMOKE_ELF)" \
		-NegativeElf "$(NEGATIVE_ELF)"

test-memory: $(PRODUCTION_ELF) $(MEMORY_SMOKE_ELF) \
		$(MEMORY_NEGATIVE_ELF) $(MEMORY_DOUBLE_FREE_ELF)
	$(POWERSHELL) -NoProfile -ExecutionPolicy Bypass \
		-File ../kernel/core/memory/tests/run_memory_tests.ps1 \
		-Nm "$(NM)" \
		-Qemu "$(QEMU)" \
		-ProductionElf "$(PRODUCTION_ELF)" \
		-SmokeElf "$(MEMORY_SMOKE_ELF)" \
		-NegativeElf "$(MEMORY_NEGATIVE_ELF)" \
		-DoubleFreeElf "$(MEMORY_DOUBLE_FREE_ELF)"

test-vm: $(PRODUCTION_ELF) $(VM_SMOKE_ELF) $(VM_NEGATIVE_ELF)
	$(POWERSHELL) -NoProfile -ExecutionPolicy Bypass \
		-File ../kernel/core/vm/tests/run_vm_tests.ps1 \
		-Nm "$(NM)" \
		-Qemu "$(QEMU)" \
		-ProductionElf "$(PRODUCTION_ELF)" \
		-SmokeElf "$(VM_SMOKE_ELF)" \
		-NegativeElf "$(VM_NEGATIVE_ELF)"

$(BUILD_DIR):
	$(POWERSHELL) -NoProfile -Command \
		"New-Item -ItemType Directory -Force -Path '$(BUILD_DIR)' | Out-Null"

$(BUILD_DIR)/entry.o: entry.S include/boot_config.h | $(BUILD_DIR)
	$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/kernel_main.o: kernel_main.c include/boot_config.h \
		../kernel/core/arch/riscv/csr.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/memory.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/memory.o: ../kernel/core/memory/memory.c \
		../kernel/core/memory/memory_internal.h \
		include/linker_symbols.h \
		../kernel/include/api/core/memory.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/vm.o: ../kernel/core/vm/vm.c \
		../kernel/core/vm/vm_internal.h \
		include/linker_symbols.h \
		../kernel/include/api/core/memory.h \
		../kernel/include/api/core/usercopy.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/boot_smoke.o: tests/boot_smoke.c include/boot_config.h \
		include/linker_symbols.h \
		../kernel/core/arch/riscv/csr.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_BOOT_TEST_HARTS=4 -c $< -o $@

$(BUILD_DIR)/boot_negative.o: tests/boot_smoke.c include/boot_config.h \
		include/linker_symbols.h \
		../kernel/core/arch/riscv/csr.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_BOOT_TEST_HARTS=4 \
		-DMINIRV_BOOT_TEST_FORCE_FAILURE -c $< -o $@

$(BUILD_DIR)/memory_smoke.o: ../kernel/core/memory/tests/memory_smoke.c \
		../kernel/core/memory/memory_internal.h \
		include/linker_symbols.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_MEMORY_TEST_HARTS=4 -c $< -o $@

$(BUILD_DIR)/memory_negative.o: ../kernel/core/memory/tests/memory_smoke.c \
		../kernel/core/memory/memory_internal.h \
		include/linker_symbols.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_MEMORY_TEST_HARTS=4 \
		-DMINIRV_MEMORY_TEST_FORCE_FAILURE -c $< -o $@

$(BUILD_DIR)/memory_double_free.o: ../kernel/core/memory/tests/memory_smoke.c \
		../kernel/core/memory/memory_internal.h \
		include/linker_symbols.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_MEMORY_TEST_HARTS=4 \
		-DMINIRV_MEMORY_TEST_DOUBLE_FREE -c $< -o $@

$(BUILD_DIR)/vm_smoke.o: ../kernel/core/vm/tests/vm_smoke.c \
		../kernel/core/vm/vm_internal.h \
		include/linker_symbols.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_VM_TEST_HARTS=4 -c $< -o $@

$(BUILD_DIR)/vm_negative.o: ../kernel/core/vm/tests/vm_smoke.c \
		../kernel/core/vm/vm_internal.h \
		include/linker_symbols.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_VM_TEST_HARTS=4 \
		-DMINIRV_VM_TEST_FORCE_FAILURE -c $< -o $@

$(PRODUCTION_ELF): $(BUILD_DIR)/entry.o $(BUILD_DIR)/kernel_main.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/kernel_main.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o -o $@

$(SMOKE_ELF): $(BUILD_DIR)/entry.o $(BUILD_DIR)/boot_smoke.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/boot_smoke.o -o $@

$(NEGATIVE_ELF): $(BUILD_DIR)/entry.o $(BUILD_DIR)/boot_negative.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/boot_negative.o -o $@

$(MEMORY_SMOKE_ELF): $(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/memory_smoke.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/memory_smoke.o -o $@

$(MEMORY_NEGATIVE_ELF): $(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/memory_negative.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/memory_negative.o -o $@

$(MEMORY_DOUBLE_FREE_ELF): $(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/memory_double_free.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/memory_double_free.o -o $@

$(VM_SMOKE_ELF): $(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/vm_smoke.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/vm_smoke.o -o $@

$(VM_NEGATIVE_ELF): $(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/vm_negative.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/vm_negative.o -o $@
