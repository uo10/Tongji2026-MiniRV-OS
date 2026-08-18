TOOLCHAIN_PREFIX ?= riscv64-unknown-elf-

CC := $(TOOLCHAIN_PREFIX)gcc
NM := $(TOOLCHAIN_PREFIX)nm
READELF := $(TOOLCHAIN_PREFIX)readelf
QEMU ?= qemu-system-riscv64
POWERSHELL ?= powershell.exe
PYTHON ?= python3
FS_IMAGE ?= ../fs.img
CPUS ?= 1
MEMORY ?= 128M
SYSTEM_TEST_TIMEOUT ?= 20
REGRESSION_ROUND ?= manual
SYSTEM_TEST_LOG ?= $(BUILD_DIR)/system-integration-round-$(REGRESSION_ROUND)-cpus-$(CPUS).log
SYSTEM_PERSISTENCE_LOG_PREFIX ?= $(BUILD_DIR)/system-persistence-round-$(REGRESSION_ROUND)-cpus-$(CPUS)
SYSTEM_JOURNAL_LOG ?= $(BUILD_DIR)/system-journal-recovery-round-$(REGRESSION_ROUND)-cpus-$(CPUS).log

BUILD_DIR := build
IO_BUILD_DIR ?= ../build/io
PRODUCTION_ELF := $(BUILD_DIR)/minirv-boot.elf
SMOKE_ELF := $(BUILD_DIR)/boot-smoke.elf
NEGATIVE_ELF := $(BUILD_DIR)/boot-negative.elf
MEMORY_SMOKE_ELF := $(BUILD_DIR)/memory-smoke.elf
MEMORY_NEGATIVE_ELF := $(BUILD_DIR)/memory-negative.elf
MEMORY_DOUBLE_FREE_ELF := $(BUILD_DIR)/memory-double-free.elf
VM_SMOKE_ELF := $(BUILD_DIR)/vm-smoke.elf
VM_NEGATIVE_ELF := $(BUILD_DIR)/vm-negative.elf
VM_CLONE_SMOKE_ELF := $(BUILD_DIR)/vm-clone-smoke.elf
VM_CLONE_NEGATIVE_ELF := $(BUILD_DIR)/vm-clone-negative.elf
SYNC_SMOKE_ELF := $(BUILD_DIR)/sync-smoke.elf
SYNC_NEGATIVE_ELF := $(BUILD_DIR)/sync-negative.elf
SYNC_DOUBLE_ACQUIRE_ELF := $(BUILD_DIR)/sync-double-acquire.elf
SYNC_WRONG_RELEASE_ELF := $(BUILD_DIR)/sync-wrong-release.elf
SLEEPLOCK_SMOKE_ELF := $(BUILD_DIR)/sleeplock-smoke.elf
SLEEPLOCK_NEGATIVE_ELF := $(BUILD_DIR)/sleeplock-negative.elf
SLEEPLOCK_UNINITIALIZED_ELF := \
	$(BUILD_DIR)/sleeplock-uninitialized.elf
SLEEPLOCK_NO_PROCESS_ELF := $(BUILD_DIR)/sleeplock-no-process.elf
SLEEPLOCK_RECURSIVE_ELF := $(BUILD_DIR)/sleeplock-recursive.elf
SLEEPLOCK_UNLOCKED_RELEASE_ELF := \
	$(BUILD_DIR)/sleeplock-unlocked-release.elf
SLEEPLOCK_WRONG_OWNER_ELF := \
	$(BUILD_DIR)/sleeplock-wrong-owner.elf
SLEEPLOCK_WITH_SPINLOCK_ELF := \
	$(BUILD_DIR)/sleeplock-with-spinlock.elf
INTERRUPT_SMOKE_ELF := $(BUILD_DIR)/interrupt-smoke.elf
INTERRUPT_NEGATIVE_ELF := $(BUILD_DIR)/interrupt-negative.elf
INTERRUPT_INVALID_SOURCE_ELF := \
	$(BUILD_DIR)/interrupt-invalid-source.elf
INTERRUPT_DUPLICATE_HANDLER_ELF := \
	$(BUILD_DIR)/interrupt-duplicate-handler.elf
INTERRUPT_LATE_HANDLER_ELF := \
	$(BUILD_DIR)/interrupt-late-handler.elf
KLOG_SMOKE_ELF := $(BUILD_DIR)/klog-smoke.elf
KLOG_NEGATIVE_ELF := $(BUILD_DIR)/klog-negative.elf
KLOG_DUPLICATE_INIT_ELF := \
	$(BUILD_DIR)/klog-duplicate-init.elf
KLOG_INVALID_LEVEL_ELF := \
	$(BUILD_DIR)/klog-invalid-level.elf
KLOG_UNINITIALIZED_ELF := \
	$(BUILD_DIR)/klog-uninitialized.elf
KLOG_PANIC_LOCKED_ELF := \
	$(BUILD_DIR)/klog-panic-locked.elf
TRAP_SMOKE_ELF := $(BUILD_DIR)/trap-smoke.elf
TRAP_NEGATIVE_ELF := $(BUILD_DIR)/trap-negative.elf
TRAP_ILLEGAL_INSTRUCTION_ELF := \
	$(BUILD_DIR)/trap-illegal-instruction.elf
SYSCALL_SMOKE_ELF := $(BUILD_DIR)/syscall-smoke.elf
SYSCALL_NEGATIVE_ELF := $(BUILD_DIR)/syscall-negative.elf
SYSCALL_UNINITIALIZED_ELF := \
	$(BUILD_DIR)/syscall-uninitialized.elf
SYSCALL_NO_CONTEXT_ELF := \
	$(BUILD_DIR)/syscall-no-context.elf
SYSCALL_REENTRANT_ELF := \
	$(BUILD_DIR)/syscall-reentrant.elf
PROCESS_SMOKE_ELF := $(BUILD_DIR)/process-smoke.elf
PROCESS_NEGATIVE_ELF := $(BUILD_DIR)/process-negative.elf
PROCESS_UNINITIALIZED_ELF := \
	$(BUILD_DIR)/process-uninitialized.elf
PROCESS_DOUBLE_ATTACH_ELF := \
	$(BUILD_DIR)/process-double-attach.elf
PROCESS_REAP_RUNNING_ELF := \
	$(BUILD_DIR)/process-reap-running.elf
PROCESS_INVALID_SLEEP_ELF := \
	$(BUILD_DIR)/process-invalid-sleep.elf
PROCESS_LIFECYCLE_SMOKE_ELF := \
	$(BUILD_DIR)/process-lifecycle-smoke.elf
PROCESS_LIFECYCLE_NEGATIVE_ELF := \
	$(BUILD_DIR)/process-lifecycle-negative.elf
PROCESS_LIFECYCLE_SLEEP_WITHOUT_LOCK_ELF := \
	$(BUILD_DIR)/process-lifecycle-sleep-without-lock.elf
PROCESS_LIFECYCLE_NULL_CHANNEL_ELF := \
	$(BUILD_DIR)/process-lifecycle-null-channel.elf
PROCESS_LIFECYCLE_WAIT_WITH_LOCK_ELF := \
	$(BUILD_DIR)/process-lifecycle-wait-with-lock.elf
PROCESS_LIFECYCLE_EXIT_WITH_LOCK_ELF := \
	$(BUILD_DIR)/process-lifecycle-exit-with-lock.elf
PROCESS_LIFECYCLE_IO_CONTEXT_ELF := \
	$(BUILD_DIR)/process-lifecycle-io-context.elf
PROCESS_LIFECYCLE_EXIT_WITH_CHILD_ELF := \
	$(BUILD_DIR)/process-lifecycle-exit-with-child.elf
PROCESS_REAPER_SMOKE_ELF := $(BUILD_DIR)/process-reaper-smoke.elf
PROCESS_REAPER_NEGATIVE_ELF := \
	$(BUILD_DIR)/process-reaper-negative.elf
PROCESS_REAPER_EXIT_ELF := $(BUILD_DIR)/process-reaper-exit.elf
PROCESS_REAPER_DUPLICATE_ELF := \
	$(BUILD_DIR)/process-reaper-duplicate.elf
PROCESS_REAPER_INVALID_ELF := \
	$(BUILD_DIR)/process-reaper-invalid.elf
PROCESS_REAPER_LOCKED_ELF := \
	$(BUILD_DIR)/process-reaper-locked.elf
PROCESS_KILL_SMOKE_ELF := $(BUILD_DIR)/process-kill-smoke.elf
PROCESS_KILL_NEGATIVE_ELF := \
	$(BUILD_DIR)/process-kill-negative.elf
PROCESS_KILL_NO_CURRENT_ELF := \
	$(BUILD_DIR)/process-kill-no-current.elf
PROCESS_KILL_LOCKED_ELF := \
	$(BUILD_DIR)/process-kill-locked.elf
SCHEDULER_SMOKE_ELF := $(BUILD_DIR)/scheduler-smoke.elf
SCHEDULER_NEGATIVE_ELF := $(BUILD_DIR)/scheduler-negative.elf
SCHEDULER_UNINITIALIZED_ELF := \
	$(BUILD_DIR)/scheduler-uninitialized.elf
SCHEDULER_UNPREPARED_ELF := \
	$(BUILD_DIR)/scheduler-unprepared.elf
SCHEDULER_NO_CURRENT_ELF := \
	$(BUILD_DIR)/scheduler-no-current.elf
SCHEDULER_LOCKED_YIELD_ELF := \
	$(BUILD_DIR)/scheduler-locked-yield.elf
SCHEDULER_RETURNED_ENTRY_ELF := \
	$(BUILD_DIR)/scheduler-returned-entry.elf
USER_TRAP_SMOKE_ELF := $(BUILD_DIR)/user-trap-smoke.elf
USER_TRAP_NEGATIVE_ELF := $(BUILD_DIR)/user-trap-negative.elf
USER_TRAP_NO_CURRENT_ELF := \
	$(BUILD_DIR)/user-trap-no-current.elf
USER_TRAP_UNPREPARED_ELF := \
	$(BUILD_DIR)/user-trap-unprepared.elf
USER_TRAP_INVALID_RETURN_ELF := \
	$(BUILD_DIR)/user-trap-invalid-return.elf
USER_TRAP_ILLEGAL_INSTRUCTION_ELF := \
	$(BUILD_DIR)/user-trap-illegal-instruction.elf
PREEMPTION_SMOKE_ELF := $(BUILD_DIR)/preemption-smoke.elf
PREEMPTION_NEGATIVE_ELF := $(BUILD_DIR)/preemption-negative.elf
PREEMPTION_NO_CURRENT_ELF := \
	$(BUILD_DIR)/preemption-no-current.elf
PREEMPTION_ENABLED_INTERRUPTS_ELF := \
	$(BUILD_DIR)/preemption-enabled-interrupts.elf
PREEMPTION_ATTACHED_CONTEXT_ELF := \
	$(BUILD_DIR)/preemption-attached-context.elf
PREEMPTION_TIMER_DISABLED_ELF := \
	$(BUILD_DIR)/preemption-timer-disabled.elf
FORK_SMOKE_ELF := $(BUILD_DIR)/fork-smoke.elf
FORK_NEGATIVE_ELF := $(BUILD_DIR)/fork-negative.elf
FORK_IO_FAILURE_ELF := $(BUILD_DIR)/fork-io-failure.elf
FORK_TRAP_OOM_ELF := $(BUILD_DIR)/fork-trap-oom.elf
FORK_NO_CURRENT_ELF := $(BUILD_DIR)/fork-no-current.elf
FORK_LOCKED_ELF := $(BUILD_DIR)/fork-locked.elf
EXEC_SMOKE_ELF := $(BUILD_DIR)/exec-smoke.elf
EXEC_NEGATIVE_ELF := $(BUILD_DIR)/exec-negative.elf
EXEC_OOM_ELF := $(BUILD_DIR)/exec-oom.elf
EXEC_NO_CURRENT_ELF := $(BUILD_DIR)/exec-no-current.elf
EXEC_LOCKED_ELF := $(BUILD_DIR)/exec-locked.elf
FIRST_USER_SMOKE_ELF := $(BUILD_DIR)/first-user-smoke.elf
FIRST_USER_NEGATIVE_ELF := $(BUILD_DIR)/first-user-negative.elf
FIRST_USER_ROLLBACK_ELF := $(BUILD_DIR)/first-user-rollback.elf
FIRST_USER_DUPLICATE_ELF := $(BUILD_DIR)/first-user-duplicate.elf
FIRST_USER_LOCKED_ELF := $(BUILD_DIR)/first-user-locked.elf
FIRST_USER_CURRENT_ELF := $(BUILD_DIR)/first-user-current.elf
FIRST_USER_WRONG_HART_ELF := $(BUILD_DIR)/first-user-wrong-hart.elf

IO_OBJECTS := \
	$(IO_BUILD_DIR)/uart.o \
	$(IO_BUILD_DIR)/console.o \
	$(IO_BUILD_DIR)/virtio_blk.o \
	$(IO_BUILD_DIR)/buffer_cache.o \
	$(IO_BUILD_DIR)/journal.o \
	$(IO_BUILD_DIR)/superblock.o \
	$(IO_BUILD_DIR)/bitmap.o \
	$(IO_BUILD_DIR)/inode.o \
	$(IO_BUILD_DIR)/directory.o \
	$(IO_BUILD_DIR)/path.o \
	$(IO_BUILD_DIR)/pipe.o \
	$(IO_BUILD_DIR)/file.o \
	$(IO_BUILD_DIR)/namespace.o \
	$(IO_BUILD_DIR)/process_io.o \
	$(IO_BUILD_DIR)/file_syscalls.o

USER_TRAP_COMMON_OBJECTS := \
	$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
	$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
	$(BUILD_DIR)/interrupt.o \
	$(BUILD_DIR)/kernel_trap_vector.o $(BUILD_DIR)/trap.o \
	$(BUILD_DIR)/user_trap.o \
	$(BUILD_DIR)/user_trap_vector.o \
	$(BUILD_DIR)/syscall.o $(BUILD_DIR)/process.o \
	$(BUILD_DIR)/scheduler.o \
	$(BUILD_DIR)/scheduler_context.o \
	$(BUILD_DIR)/user_trap_program.o

PREEMPTION_COMMON_OBJECTS := \
	$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
	$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
	$(BUILD_DIR)/interrupt.o \
	$(BUILD_DIR)/kernel_trap_vector.o $(BUILD_DIR)/trap.o \
	$(BUILD_DIR)/user_trap.o \
	$(BUILD_DIR)/user_trap_vector.o \
	$(BUILD_DIR)/syscall.o $(BUILD_DIR)/process.o \
	$(BUILD_DIR)/scheduler.o \
	$(BUILD_DIR)/scheduler_context.o \
	$(BUILD_DIR)/preemption_program.o

FORK_COMMON_OBJECTS := \
	$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
	$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
	$(BUILD_DIR)/interrupt.o \
	$(BUILD_DIR)/kernel_trap_vector.o $(BUILD_DIR)/trap.o \
	$(BUILD_DIR)/user_trap.o \
	$(BUILD_DIR)/user_trap_vector.o \
	$(BUILD_DIR)/syscall.o $(BUILD_DIR)/process.o \
	$(BUILD_DIR)/scheduler.o \
	$(BUILD_DIR)/scheduler_context.o \
	$(BUILD_DIR)/fork.o \
	$(BUILD_DIR)/fork_process_io_double.o \
	$(BUILD_DIR)/fork_program.o

EXEC_COMMON_OBJECTS := \
	$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
	$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
	$(BUILD_DIR)/interrupt.o \
	$(BUILD_DIR)/kernel_trap_vector.o $(BUILD_DIR)/trap.o \
	$(BUILD_DIR)/user_trap.o \
	$(BUILD_DIR)/user_trap_vector.o \
	$(BUILD_DIR)/syscall.o $(BUILD_DIR)/process.o \
	$(BUILD_DIR)/fork.o $(BUILD_DIR)/exec.o \
	$(BUILD_DIR)/process_syscalls.o \
	$(BUILD_DIR)/scheduler.o \
	$(BUILD_DIR)/scheduler_context.o \
	$(BUILD_DIR)/fork_process_io_double.o \
	$(BUILD_DIR)/exec_vfs_double.o \
	$(BUILD_DIR)/exec_program.o

FIRST_USER_COMMON_OBJECTS := \
	$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
	$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
	$(BUILD_DIR)/interrupt.o \
	$(BUILD_DIR)/kernel_trap_vector.o $(BUILD_DIR)/trap.o \
	$(BUILD_DIR)/user_trap.o \
	$(BUILD_DIR)/user_trap_vector.o \
	$(BUILD_DIR)/syscall.o $(BUILD_DIR)/process.o \
	$(BUILD_DIR)/fork.o $(BUILD_DIR)/exec.o \
	$(BUILD_DIR)/first_user.o \
	$(BUILD_DIR)/process_syscalls.o \
	$(BUILD_DIR)/scheduler.o \
	$(BUILD_DIR)/scheduler_context.o \
	$(BUILD_DIR)/fork_process_io_double.o \
	$(BUILD_DIR)/exec_vfs_double.o \
	$(BUILD_DIR)/first_user_storage_double.o \
	$(BUILD_DIR)/first_user_program.o

PROCESS_KILL_COMMON_OBJECTS := \
	$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
	$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
	$(BUILD_DIR)/interrupt.o \
	$(BUILD_DIR)/kernel_trap_vector.o $(BUILD_DIR)/trap.o \
	$(BUILD_DIR)/user_trap.o \
	$(BUILD_DIR)/user_trap_vector.o \
	$(BUILD_DIR)/syscall.o $(BUILD_DIR)/process.o \
	$(BUILD_DIR)/fork.o $(BUILD_DIR)/exec.o \
	$(BUILD_DIR)/process_syscalls.o \
	$(BUILD_DIR)/scheduler.o \
	$(BUILD_DIR)/scheduler_context.o \
	$(BUILD_DIR)/fork_process_io_double.o \
	$(BUILD_DIR)/exec_vfs_double.o \
	$(BUILD_DIR)/exec_program.o \
	$(BUILD_DIR)/process_kill_program.o

KLOG_COMMON_OBJECTS := \
	$(BUILD_DIR)/entry.o \
	$(BUILD_DIR)/spinlock.o \
	$(BUILD_DIR)/klog.o \
	$(IO_BUILD_DIR)/uart.o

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

.PHONY: all qemu test test-boot test-memory test-vm test-vm-clone test-sync \
	test-sleeplock \
	test-interrupt test-klog test-trap test-syscall test-process \
	test-process-lifecycle test-process-reaper test-process-kill \
	test-scheduler test-user-trap \
	test-preemption test-fork test-exec test-first-user \
	test-system-integration io-production

all: $(PRODUCTION_ELF)

qemu: $(PRODUCTION_ELF)
	$(QEMU) -machine virt \
		-global virtio-mmio.force-legacy=true \
		-bios none -kernel "$(PRODUCTION_ELF)" \
		-m "$(MEMORY)" -smp "$(CPUS)" \
		-drive file="$(FS_IMAGE)",format=raw,if=none,id=minirvfs \
		-device virtio-blk-device,drive=minirvfs,bus=virtio-mmio-bus.0 \
		-nographic -no-reboot

test: test-boot test-memory test-vm test-vm-clone test-sync test-sleeplock \
	test-interrupt test-klog \
	test-trap test-syscall test-process \
	test-process-lifecycle test-process-reaper test-process-kill \
	test-scheduler test-user-trap \
	test-preemption test-fork test-exec test-first-user

test-system-integration: $(PRODUCTION_ELF)
	$(PYTHON) tests/run_system_integration_test.py \
		--kernel "$(PRODUCTION_ELF)" \
		--image "$(FS_IMAGE)" \
		--qemu-path "$(QEMU)" \
		--cpus "$(CPUS)" \
		--memory "$(MEMORY)" \
		--log "$(SYSTEM_TEST_LOG)" \
		--timeout "$(SYSTEM_TEST_TIMEOUT)"
	$(PYTHON) tests/run_system_persistence_test.py \
		--kernel "$(PRODUCTION_ELF)" \
		--image "$(FS_IMAGE)" \
		--qemu-path "$(QEMU)" \
		--cpus "$(CPUS)" \
		--memory "$(MEMORY)" \
		--log-prefix "$(SYSTEM_PERSISTENCE_LOG_PREFIX)" \
		--timeout "$(SYSTEM_TEST_TIMEOUT)"
	$(PYTHON) tests/run_fs_journal_recovery_test.py \
		--kernel "$(PRODUCTION_ELF)" \
		--image "$(FS_IMAGE)" \
		--qemu-path "$(QEMU)" \
		--cpus "$(CPUS)" \
		--memory "$(MEMORY)" \
		--log "$(SYSTEM_JOURNAL_LOG)" \
		--timeout "$(SYSTEM_TEST_TIMEOUT)"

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

test-vm-clone: $(PRODUCTION_ELF) $(VM_CLONE_SMOKE_ELF) \
		$(VM_CLONE_NEGATIVE_ELF)
	$(POWERSHELL) -NoProfile -ExecutionPolicy Bypass \
		-File ../kernel/core/vm/tests/run_vm_clone_tests.ps1 \
		-Nm "$(NM)" \
		-Qemu "$(QEMU)" \
		-ProductionElf "$(PRODUCTION_ELF)" \
		-SmokeElf "$(VM_CLONE_SMOKE_ELF)" \
		-NegativeElf "$(VM_CLONE_NEGATIVE_ELF)"

test-sync: $(PRODUCTION_ELF) $(SYNC_SMOKE_ELF) \
		$(SYNC_NEGATIVE_ELF) $(SYNC_DOUBLE_ACQUIRE_ELF) \
		$(SYNC_WRONG_RELEASE_ELF)
	$(POWERSHELL) -NoProfile -ExecutionPolicy Bypass \
		-File ../kernel/core/sync/tests/run_sync_tests.ps1 \
		-Nm "$(NM)" \
		-Qemu "$(QEMU)" \
		-ProductionElf "$(PRODUCTION_ELF)" \
		-SmokeElf "$(SYNC_SMOKE_ELF)" \
		-NegativeElf "$(SYNC_NEGATIVE_ELF)" \
		-DoubleAcquireElf "$(SYNC_DOUBLE_ACQUIRE_ELF)" \
		-WrongReleaseElf "$(SYNC_WRONG_RELEASE_ELF)"

test-sleeplock: $(PRODUCTION_ELF) $(SLEEPLOCK_SMOKE_ELF) \
		$(SLEEPLOCK_NEGATIVE_ELF) $(SLEEPLOCK_UNINITIALIZED_ELF) \
		$(SLEEPLOCK_NO_PROCESS_ELF) $(SLEEPLOCK_RECURSIVE_ELF) \
		$(SLEEPLOCK_UNLOCKED_RELEASE_ELF) \
		$(SLEEPLOCK_WRONG_OWNER_ELF) \
		$(SLEEPLOCK_WITH_SPINLOCK_ELF)
	$(POWERSHELL) -NoProfile -ExecutionPolicy Bypass \
		-File ../kernel/core/sync/tests/run_sleeplock_tests.ps1 \
		-Nm "$(NM)" \
		-Qemu "$(QEMU)" \
		-ProductionElf "$(PRODUCTION_ELF)" \
		-SmokeElf "$(SLEEPLOCK_SMOKE_ELF)" \
		-NegativeElf "$(SLEEPLOCK_NEGATIVE_ELF)" \
		-UninitializedElf "$(SLEEPLOCK_UNINITIALIZED_ELF)" \
		-NoProcessElf "$(SLEEPLOCK_NO_PROCESS_ELF)" \
		-RecursiveElf "$(SLEEPLOCK_RECURSIVE_ELF)" \
		-UnlockedReleaseElf "$(SLEEPLOCK_UNLOCKED_RELEASE_ELF)" \
		-WrongOwnerElf "$(SLEEPLOCK_WRONG_OWNER_ELF)" \
		-WithSpinlockElf "$(SLEEPLOCK_WITH_SPINLOCK_ELF)"

test-interrupt: $(PRODUCTION_ELF) $(INTERRUPT_SMOKE_ELF) \
		$(INTERRUPT_NEGATIVE_ELF) $(INTERRUPT_INVALID_SOURCE_ELF) \
		$(INTERRUPT_DUPLICATE_HANDLER_ELF) \
		$(INTERRUPT_LATE_HANDLER_ELF)
	$(POWERSHELL) -NoProfile -ExecutionPolicy Bypass \
		-File ../kernel/core/interrupt/tests/run_interrupt_tests.ps1 \
		-Nm "$(NM)" \
		-Qemu "$(QEMU)" \
		-ProductionElf "$(PRODUCTION_ELF)" \
		-SmokeElf "$(INTERRUPT_SMOKE_ELF)" \
		-NegativeElf "$(INTERRUPT_NEGATIVE_ELF)" \
		-InvalidSourceElf "$(INTERRUPT_INVALID_SOURCE_ELF)" \
		-DuplicateHandlerElf "$(INTERRUPT_DUPLICATE_HANDLER_ELF)" \
		-LateHandlerElf "$(INTERRUPT_LATE_HANDLER_ELF)"

test-klog: $(PRODUCTION_ELF) $(KLOG_SMOKE_ELF) \
		$(KLOG_NEGATIVE_ELF) $(KLOG_DUPLICATE_INIT_ELF) \
		$(KLOG_INVALID_LEVEL_ELF) $(KLOG_UNINITIALIZED_ELF) \
		$(KLOG_PANIC_LOCKED_ELF)
	$(POWERSHELL) -NoProfile -ExecutionPolicy Bypass \
		-File ../kernel/core/klog/tests/run_klog_tests.ps1 \
		-Nm "$(NM)" \
		-Qemu "$(QEMU)" \
		-ProductionElf "$(PRODUCTION_ELF)" \
		-SmokeElf "$(KLOG_SMOKE_ELF)" \
		-NegativeElf "$(KLOG_NEGATIVE_ELF)" \
		-DuplicateInitElf "$(KLOG_DUPLICATE_INIT_ELF)" \
		-InvalidLevelElf "$(KLOG_INVALID_LEVEL_ELF)" \
		-UninitializedElf "$(KLOG_UNINITIALIZED_ELF)" \
		-PanicLockedElf "$(KLOG_PANIC_LOCKED_ELF)"

test-trap: $(PRODUCTION_ELF) $(TRAP_SMOKE_ELF) \
		$(TRAP_NEGATIVE_ELF) $(TRAP_ILLEGAL_INSTRUCTION_ELF)
	$(POWERSHELL) -NoProfile -ExecutionPolicy Bypass \
		-File ../kernel/core/trap/tests/run_trap_tests.ps1 \
		-Nm "$(NM)" \
		-Qemu "$(QEMU)" \
		-ProductionElf "$(PRODUCTION_ELF)" \
		-SmokeElf "$(TRAP_SMOKE_ELF)" \
		-NegativeElf "$(TRAP_NEGATIVE_ELF)" \
		-IllegalInstructionElf "$(TRAP_ILLEGAL_INSTRUCTION_ELF)"

test-user-trap: $(PRODUCTION_ELF) $(USER_TRAP_SMOKE_ELF) \
		$(USER_TRAP_NEGATIVE_ELF) \
		$(USER_TRAP_NO_CURRENT_ELF) \
		$(USER_TRAP_UNPREPARED_ELF) \
		$(USER_TRAP_INVALID_RETURN_ELF) \
		$(USER_TRAP_ILLEGAL_INSTRUCTION_ELF)
	$(POWERSHELL) -NoProfile -ExecutionPolicy Bypass \
		-File ../kernel/core/trap/tests/run_user_trap_tests.ps1 \
		-Nm "$(NM)" \
		-Qemu "$(QEMU)" \
		-ProductionElf "$(PRODUCTION_ELF)" \
		-SmokeElf "$(USER_TRAP_SMOKE_ELF)" \
		-NegativeElf "$(USER_TRAP_NEGATIVE_ELF)" \
		-NoCurrentElf "$(USER_TRAP_NO_CURRENT_ELF)" \
		-UnpreparedElf "$(USER_TRAP_UNPREPARED_ELF)" \
		-InvalidReturnElf "$(USER_TRAP_INVALID_RETURN_ELF)" \
		-IllegalInstructionElf \
		"$(USER_TRAP_ILLEGAL_INSTRUCTION_ELF)"

test-preemption: $(PRODUCTION_ELF) $(PREEMPTION_SMOKE_ELF) \
		$(PREEMPTION_NEGATIVE_ELF) \
		$(PREEMPTION_NO_CURRENT_ELF) \
		$(PREEMPTION_ENABLED_INTERRUPTS_ELF) \
		$(PREEMPTION_ATTACHED_CONTEXT_ELF) \
		$(PREEMPTION_TIMER_DISABLED_ELF)
	$(POWERSHELL) -NoProfile -ExecutionPolicy Bypass \
		-File ../kernel/core/scheduler/tests/run_preemption_tests.ps1 \
		-Nm "$(NM)" \
		-Qemu "$(QEMU)" \
		-ProductionElf "$(PRODUCTION_ELF)" \
		-SmokeElf "$(PREEMPTION_SMOKE_ELF)" \
		-NegativeElf "$(PREEMPTION_NEGATIVE_ELF)" \
		-NoCurrentElf "$(PREEMPTION_NO_CURRENT_ELF)" \
		-EnabledInterruptsElf \
		"$(PREEMPTION_ENABLED_INTERRUPTS_ELF)" \
		-AttachedContextElf \
		"$(PREEMPTION_ATTACHED_CONTEXT_ELF)" \
		-TimerDisabledElf \
		"$(PREEMPTION_TIMER_DISABLED_ELF)"

test-fork: $(PRODUCTION_ELF) $(FORK_SMOKE_ELF) \
		$(FORK_NEGATIVE_ELF) $(FORK_IO_FAILURE_ELF) \
		$(FORK_TRAP_OOM_ELF) $(FORK_NO_CURRENT_ELF) \
		$(FORK_LOCKED_ELF)
	$(POWERSHELL) -NoProfile -ExecutionPolicy Bypass \
		-File ../kernel/core/process/tests/run_fork_tests.ps1 \
		-Nm "$(NM)" \
		-Qemu "$(QEMU)" \
		-ProductionElf "$(PRODUCTION_ELF)" \
		-SmokeElf "$(FORK_SMOKE_ELF)" \
		-NegativeElf "$(FORK_NEGATIVE_ELF)" \
		-IoFailureElf "$(FORK_IO_FAILURE_ELF)" \
		-TrapOomElf "$(FORK_TRAP_OOM_ELF)" \
		-NoCurrentElf "$(FORK_NO_CURRENT_ELF)" \
		-LockedElf "$(FORK_LOCKED_ELF)"

test-exec: $(PRODUCTION_ELF) $(EXEC_SMOKE_ELF) \
		$(EXEC_NEGATIVE_ELF) $(EXEC_OOM_ELF) \
		$(EXEC_NO_CURRENT_ELF) $(EXEC_LOCKED_ELF)
	$(POWERSHELL) -NoProfile -ExecutionPolicy Bypass \
		-File ../kernel/core/process/tests/run_exec_tests.ps1 \
		-Nm "$(NM)" \
		-Qemu "$(QEMU)" \
		-ProductionElf "$(PRODUCTION_ELF)" \
		-SmokeElf "$(EXEC_SMOKE_ELF)" \
		-NegativeElf "$(EXEC_NEGATIVE_ELF)" \
		-OomElf "$(EXEC_OOM_ELF)" \
		-NoCurrentElf "$(EXEC_NO_CURRENT_ELF)" \
		-LockedElf "$(EXEC_LOCKED_ELF)"

test-first-user: $(PRODUCTION_ELF) $(FIRST_USER_SMOKE_ELF) \
		$(FIRST_USER_NEGATIVE_ELF) $(FIRST_USER_ROLLBACK_ELF) \
		$(FIRST_USER_DUPLICATE_ELF) $(FIRST_USER_LOCKED_ELF) \
		$(FIRST_USER_CURRENT_ELF) $(FIRST_USER_WRONG_HART_ELF)
	$(POWERSHELL) -NoProfile -ExecutionPolicy Bypass \
		-File ../kernel/core/process/tests/run_first_user_tests.ps1 \
		-Nm "$(NM)" \
		-Qemu "$(QEMU)" \
		-ProductionElf "$(PRODUCTION_ELF)" \
		-SmokeElf "$(FIRST_USER_SMOKE_ELF)" \
		-NegativeElf "$(FIRST_USER_NEGATIVE_ELF)" \
		-RollbackElf "$(FIRST_USER_ROLLBACK_ELF)" \
		-DuplicateElf "$(FIRST_USER_DUPLICATE_ELF)" \
		-LockedElf "$(FIRST_USER_LOCKED_ELF)" \
		-CurrentElf "$(FIRST_USER_CURRENT_ELF)" \
		-WrongHartElf "$(FIRST_USER_WRONG_HART_ELF)"

test-syscall: $(PRODUCTION_ELF) $(SYSCALL_SMOKE_ELF) \
		$(SYSCALL_NEGATIVE_ELF) $(SYSCALL_UNINITIALIZED_ELF) \
		$(SYSCALL_NO_CONTEXT_ELF) $(SYSCALL_REENTRANT_ELF)
	$(POWERSHELL) -NoProfile -ExecutionPolicy Bypass \
		-File ../kernel/core/syscall/tests/run_syscall_tests.ps1 \
		-Nm "$(NM)" \
		-Qemu "$(QEMU)" \
		-ProductionElf "$(PRODUCTION_ELF)" \
		-SmokeElf "$(SYSCALL_SMOKE_ELF)" \
		-NegativeElf "$(SYSCALL_NEGATIVE_ELF)" \
		-UninitializedElf "$(SYSCALL_UNINITIALIZED_ELF)" \
		-NoContextElf "$(SYSCALL_NO_CONTEXT_ELF)" \
		-ReentrantElf "$(SYSCALL_REENTRANT_ELF)"

test-process: $(PRODUCTION_ELF) $(PROCESS_SMOKE_ELF) \
		$(PROCESS_NEGATIVE_ELF) $(PROCESS_UNINITIALIZED_ELF) \
		$(PROCESS_DOUBLE_ATTACH_ELF) \
		$(PROCESS_REAP_RUNNING_ELF) \
		$(PROCESS_INVALID_SLEEP_ELF)
	$(POWERSHELL) -NoProfile -ExecutionPolicy Bypass \
		-File ../kernel/core/process/tests/run_process_tests.ps1 \
		-Nm "$(NM)" \
		-Qemu "$(QEMU)" \
		-ProductionElf "$(PRODUCTION_ELF)" \
		-SmokeElf "$(PROCESS_SMOKE_ELF)" \
		-NegativeElf "$(PROCESS_NEGATIVE_ELF)" \
		-UninitializedElf "$(PROCESS_UNINITIALIZED_ELF)" \
		-DoubleAttachElf "$(PROCESS_DOUBLE_ATTACH_ELF)" \
		-ReapRunningElf "$(PROCESS_REAP_RUNNING_ELF)" \
		-InvalidSleepElf "$(PROCESS_INVALID_SLEEP_ELF)"

test-process-lifecycle: $(PRODUCTION_ELF) \
		$(PROCESS_LIFECYCLE_SMOKE_ELF) \
		$(PROCESS_LIFECYCLE_NEGATIVE_ELF) \
		$(PROCESS_LIFECYCLE_SLEEP_WITHOUT_LOCK_ELF) \
		$(PROCESS_LIFECYCLE_NULL_CHANNEL_ELF) \
		$(PROCESS_LIFECYCLE_WAIT_WITH_LOCK_ELF) \
		$(PROCESS_LIFECYCLE_EXIT_WITH_LOCK_ELF) \
		$(PROCESS_LIFECYCLE_IO_CONTEXT_ELF) \
		$(PROCESS_LIFECYCLE_EXIT_WITH_CHILD_ELF)
	$(POWERSHELL) -NoProfile -ExecutionPolicy Bypass \
		-File ../kernel/core/process/tests/run_process_lifecycle_tests.ps1 \
		-Nm "$(NM)" \
		-Qemu "$(QEMU)" \
		-ProductionElf "$(PRODUCTION_ELF)" \
		-SmokeElf "$(PROCESS_LIFECYCLE_SMOKE_ELF)" \
		-NegativeElf "$(PROCESS_LIFECYCLE_NEGATIVE_ELF)" \
		-SleepWithoutLockElf "$(PROCESS_LIFECYCLE_SLEEP_WITHOUT_LOCK_ELF)" \
		-NullChannelElf "$(PROCESS_LIFECYCLE_NULL_CHANNEL_ELF)" \
		-WaitWithLockElf "$(PROCESS_LIFECYCLE_WAIT_WITH_LOCK_ELF)" \
		-ExitWithLockElf "$(PROCESS_LIFECYCLE_EXIT_WITH_LOCK_ELF)" \
		-IoContextElf "$(PROCESS_LIFECYCLE_IO_CONTEXT_ELF)" \
		-ExitWithChildElf "$(PROCESS_LIFECYCLE_EXIT_WITH_CHILD_ELF)"

test-process-reaper: $(PRODUCTION_ELF) \
		$(PROCESS_REAPER_SMOKE_ELF) \
		$(PROCESS_REAPER_NEGATIVE_ELF) \
		$(PROCESS_REAPER_EXIT_ELF) \
		$(PROCESS_REAPER_DUPLICATE_ELF) \
		$(PROCESS_REAPER_INVALID_ELF) \
		$(PROCESS_REAPER_LOCKED_ELF)
	$(POWERSHELL) -NoProfile -ExecutionPolicy Bypass \
		-File ../kernel/core/process/tests/run_process_reaper_tests.ps1 \
		-Nm "$(NM)" \
		-Qemu "$(QEMU)" \
		-ProductionElf "$(PRODUCTION_ELF)" \
		-SmokeElf "$(PROCESS_REAPER_SMOKE_ELF)" \
		-NegativeElf "$(PROCESS_REAPER_NEGATIVE_ELF)" \
		-ExitElf "$(PROCESS_REAPER_EXIT_ELF)" \
		-DuplicateElf "$(PROCESS_REAPER_DUPLICATE_ELF)" \
		-InvalidElf "$(PROCESS_REAPER_INVALID_ELF)" \
		-LockedElf "$(PROCESS_REAPER_LOCKED_ELF)"

test-process-kill: $(PRODUCTION_ELF) \
		$(PROCESS_KILL_SMOKE_ELF) \
		$(PROCESS_KILL_NEGATIVE_ELF) \
		$(PROCESS_KILL_NO_CURRENT_ELF) \
		$(PROCESS_KILL_LOCKED_ELF)
	$(POWERSHELL) -NoProfile -ExecutionPolicy Bypass \
		-File ../kernel/core/process/tests/run_process_kill_tests.ps1 \
		-Nm "$(NM)" \
		-Qemu "$(QEMU)" \
		-ProductionElf "$(PRODUCTION_ELF)" \
		-SmokeElf "$(PROCESS_KILL_SMOKE_ELF)" \
		-NegativeElf "$(PROCESS_KILL_NEGATIVE_ELF)" \
		-NoCurrentElf "$(PROCESS_KILL_NO_CURRENT_ELF)" \
		-LockedElf "$(PROCESS_KILL_LOCKED_ELF)"

test-scheduler: $(PRODUCTION_ELF) $(SCHEDULER_SMOKE_ELF) \
		$(SCHEDULER_NEGATIVE_ELF) \
		$(SCHEDULER_UNINITIALIZED_ELF) \
		$(SCHEDULER_UNPREPARED_ELF) \
		$(SCHEDULER_NO_CURRENT_ELF) \
		$(SCHEDULER_LOCKED_YIELD_ELF) \
		$(SCHEDULER_RETURNED_ENTRY_ELF)
	$(POWERSHELL) -NoProfile -ExecutionPolicy Bypass \
		-File ../kernel/core/scheduler/tests/run_scheduler_tests.ps1 \
		-Nm "$(NM)" \
		-Qemu "$(QEMU)" \
		-ProductionElf "$(PRODUCTION_ELF)" \
		-SmokeElf "$(SCHEDULER_SMOKE_ELF)" \
		-NegativeElf "$(SCHEDULER_NEGATIVE_ELF)" \
		-UninitializedElf "$(SCHEDULER_UNINITIALIZED_ELF)" \
		-UnpreparedElf "$(SCHEDULER_UNPREPARED_ELF)" \
		-NoCurrentElf "$(SCHEDULER_NO_CURRENT_ELF)" \
		-LockedYieldElf "$(SCHEDULER_LOCKED_YIELD_ELF)" \
		-ReturnedEntryElf "$(SCHEDULER_RETURNED_ENTRY_ELF)"

$(BUILD_DIR):
	mkdir -p $@

io-production:
	$(MAKE) -C ../kernel/io all RISCV_CC="$(CC)" \
		BUILD_DIR="$(abspath $(IO_BUILD_DIR))"

$(IO_OBJECTS): | io-production

$(BUILD_DIR)/entry.o: entry.S include/boot_config.h | $(BUILD_DIR)
	$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/kernel_main.o: kernel_main.c include/boot_config.h \
		include/observability.h \
		../kernel/core/arch/riscv/csr.h \
		../kernel/core/interrupt/interrupt_internal.h \
		../kernel/core/klog/klog_internal.h \
		../kernel/core/process/exec_internal.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/trap/user_trap_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/memory.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/core/scheduler.h \
		../kernel/include/api/core/syscall.h \
		../kernel/include/api/core/trap.h \
		../kernel/include/api/io/console.h \
		../kernel/include/api/io/file_syscalls.h \
		../kernel/include/api/io/storage.h \
		../kernel/include/base/error.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/observability.o: observability.c \
		include/observability.h include/boot_config.h \
		../kernel/core/interrupt/interrupt_internal.h \
		../kernel/core/klog/klog_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/include/api/core/memory.h \
		../kernel/include/base/types.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/klog.o: ../kernel/core/klog/klog.c \
		../kernel/core/klog/klog_internal.h \
		../kernel/core/arch/riscv/csr.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/include/api/core/sync.h \
		../kernel/include/api/io/console.h \
		../kernel/include/base/types.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

KLOG_TEST_SOURCE := ../kernel/core/klog/tests/klog_smoke.c
KLOG_TEST_HEADERS := \
	../kernel/core/klog/klog_internal.h \
	../kernel/core/arch/riscv/csr.h \
	../kernel/core/sync/sync_internal.h \
	../kernel/include/api/core/sync.h \
	../kernel/include/api/io/console.h \
	../kernel/include/base/types.h

$(BUILD_DIR)/klog_smoke.o: $(KLOG_TEST_SOURCE) \
		$(KLOG_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_KLOG_TEST_HARTS=4 \
		-c $< -o $@

$(BUILD_DIR)/klog_negative.o: $(KLOG_TEST_SOURCE) \
		$(KLOG_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_KLOG_TEST_HARTS=4 \
		-DMINIRV_KLOG_TEST_FORCE_FAILURE -c $< -o $@

$(BUILD_DIR)/klog_duplicate_init.o: $(KLOG_TEST_SOURCE) \
		$(KLOG_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_KLOG_TEST_HARTS=4 \
		-DMINIRV_KLOG_TEST_DUPLICATE_INIT -c $< -o $@

$(BUILD_DIR)/klog_invalid_level.o: $(KLOG_TEST_SOURCE) \
		$(KLOG_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_KLOG_TEST_HARTS=4 \
		-DMINIRV_KLOG_TEST_INVALID_LEVEL -c $< -o $@

$(BUILD_DIR)/klog_uninitialized.o: $(KLOG_TEST_SOURCE) \
		$(KLOG_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_KLOG_TEST_HARTS=4 \
		-DMINIRV_KLOG_TEST_UNINITIALIZED -c $< -o $@

$(BUILD_DIR)/klog_panic_locked.o: $(KLOG_TEST_SOURCE) \
		$(KLOG_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_KLOG_TEST_HARTS=4 \
		-DMINIRV_KLOG_TEST_PANIC_LOCKED -c $< -o $@

$(BUILD_DIR)/memory.o: ../kernel/core/memory/memory.c \
		../kernel/core/memory/memory_internal.h \
		../kernel/core/sync/sync_internal.h \
		include/linker_symbols.h \
		../kernel/include/api/core/memory.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/vm.o: ../kernel/core/vm/vm.c \
		../kernel/core/vm/vm_internal.h \
		include/linker_symbols.h \
		../kernel/include/api/core/memory.h \
		../kernel/include/api/core/usercopy.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/spinlock.o: ../kernel/core/sync/spinlock.c \
		../kernel/core/sync/sync_internal.h \
		include/boot_config.h \
		../kernel/core/arch/riscv/csr.h \
		../kernel/include/api/core/sync.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/sleeplock.o: ../kernel/core/sync/sleeplock.c \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/arch/riscv/csr.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/core/sync.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/interrupt.o: ../kernel/core/interrupt/interrupt.c \
		../kernel/core/interrupt/interrupt_internal.h \
		include/boot_config.h \
		../kernel/core/arch/riscv/csr.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/kernel_trap_vector.o: \
		../kernel/core/trap/kernel_trap_vector.S | $(BUILD_DIR)
	$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/trap.o: ../kernel/core/trap/trap.c \
		../kernel/core/trap/trap_internal.h \
		include/boot_config.h \
		../kernel/core/arch/riscv/csr.h \
		../kernel/core/interrupt/interrupt_internal.h \
		../kernel/include/api/core/trap.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/user_trap.o: ../kernel/core/trap/user_trap.c \
		../kernel/core/trap/user_trap_internal.h \
		../kernel/core/trap/trap_frame.h \
		../kernel/core/trap/trap_internal.h \
		include/linker_symbols.h \
		../kernel/core/arch/riscv/csr.h \
		../kernel/core/interrupt/interrupt_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/syscall/syscall_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/memory.h \
		../kernel/include/api/core/syscall.h \
		../kernel/include/api/core/trap.h \
		../kernel/include/base/constants.h \
		../kernel/include/base/error.h \
		../user/include/limits.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/user_trap_vector.o: \
		../kernel/core/trap/user_trap_vector.S \
		../kernel/core/trap/trap_frame.h | $(BUILD_DIR)
	$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/user_trap_program.o: \
		../kernel/core/trap/tests/user_trap_program.S | $(BUILD_DIR)
	$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/user_trap_smoke.o: \
		../kernel/core/trap/tests/user_trap_smoke.c \
		../kernel/core/trap/trap_frame.h \
		../kernel/core/trap/trap_internal.h \
		../kernel/core/trap/user_trap_internal.h \
		../kernel/core/interrupt/interrupt_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_USER_TRAP_TEST_HARTS=4 \
		-c $< -o $@

$(BUILD_DIR)/user_trap_negative.o: \
		../kernel/core/trap/tests/user_trap_smoke.c \
		../kernel/core/trap/trap_frame.h \
		../kernel/core/trap/trap_internal.h \
		../kernel/core/trap/user_trap_internal.h \
		../kernel/core/interrupt/interrupt_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_USER_TRAP_TEST_HARTS=4 \
		-DMINIRV_USER_TRAP_TEST_FORCE_FAILURE -c $< -o $@

$(BUILD_DIR)/user_trap_no_current.o: \
		../kernel/core/trap/tests/user_trap_smoke.c \
		../kernel/core/trap/trap_frame.h \
		../kernel/core/trap/trap_internal.h \
		../kernel/core/trap/user_trap_internal.h \
		../kernel/core/interrupt/interrupt_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_USER_TRAP_TEST_HARTS=4 \
		-DMINIRV_USER_TRAP_TEST_NO_CURRENT -c $< -o $@

$(BUILD_DIR)/user_trap_unprepared.o: \
		../kernel/core/trap/tests/user_trap_smoke.c \
		../kernel/core/trap/trap_frame.h \
		../kernel/core/trap/trap_internal.h \
		../kernel/core/trap/user_trap_internal.h \
		../kernel/core/interrupt/interrupt_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_USER_TRAP_TEST_HARTS=4 \
		-DMINIRV_USER_TRAP_TEST_UNPREPARED -c $< -o $@

$(BUILD_DIR)/user_trap_invalid_return.o: \
		../kernel/core/trap/tests/user_trap_smoke.c \
		../kernel/core/trap/trap_frame.h \
		../kernel/core/trap/trap_internal.h \
		../kernel/core/trap/user_trap_internal.h \
		../kernel/core/interrupt/interrupt_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_USER_TRAP_TEST_HARTS=4 \
		-DMINIRV_USER_TRAP_TEST_INVALID_RETURN -c $< -o $@

$(BUILD_DIR)/user_trap_illegal_instruction.o: \
		../kernel/core/trap/tests/user_trap_smoke.c \
		../kernel/core/trap/trap_frame.h \
		../kernel/core/trap/trap_internal.h \
		../kernel/core/trap/user_trap_internal.h \
		../kernel/core/interrupt/interrupt_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_USER_TRAP_TEST_HARTS=4 \
		-DMINIRV_USER_TRAP_TEST_ILLEGAL_INSTRUCTION \
		-c $< -o $@

$(BUILD_DIR)/preemption_program.o: \
		../kernel/core/scheduler/tests/preemption_program.S | \
		$(BUILD_DIR)
	$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/preemption_smoke.o: \
		../kernel/core/scheduler/tests/preemption_smoke.c \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/trap/trap_frame.h \
		../kernel/core/trap/trap_internal.h \
		../kernel/core/trap/user_trap_internal.h \
		../kernel/core/interrupt/interrupt_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_PREEMPTION_TEST_HARTS=4 \
		-c $< -o $@

$(BUILD_DIR)/preemption_negative.o: \
		../kernel/core/scheduler/tests/preemption_smoke.c \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/trap/trap_frame.h \
		../kernel/core/trap/trap_internal.h \
		../kernel/core/trap/user_trap_internal.h \
		../kernel/core/interrupt/interrupt_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_PREEMPTION_TEST_HARTS=4 \
		-DMINIRV_PREEMPTION_TEST_FORCE_FAILURE -c $< -o $@

$(BUILD_DIR)/preemption_no_current.o: \
		../kernel/core/scheduler/tests/preemption_smoke.c \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/trap/trap_frame.h \
		../kernel/core/trap/trap_internal.h \
		../kernel/core/trap/user_trap_internal.h \
		../kernel/core/interrupt/interrupt_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_PREEMPTION_TEST_HARTS=4 \
		-DMINIRV_PREEMPTION_TEST_NO_CURRENT -c $< -o $@

$(BUILD_DIR)/preemption_enabled_interrupts.o: \
		../kernel/core/scheduler/tests/preemption_smoke.c \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/trap/trap_frame.h \
		../kernel/core/trap/trap_internal.h \
		../kernel/core/trap/user_trap_internal.h \
		../kernel/core/interrupt/interrupt_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_PREEMPTION_TEST_HARTS=4 \
		-DMINIRV_PREEMPTION_TEST_ENABLED_INTERRUPTS -c $< -o $@

$(BUILD_DIR)/preemption_attached_context.o: \
		../kernel/core/scheduler/tests/preemption_smoke.c \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/trap/trap_frame.h \
		../kernel/core/trap/trap_internal.h \
		../kernel/core/trap/user_trap_internal.h \
		../kernel/core/interrupt/interrupt_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_PREEMPTION_TEST_HARTS=4 \
		-DMINIRV_PREEMPTION_TEST_ATTACHED_CONTEXT -c $< -o $@

$(BUILD_DIR)/preemption_timer_disabled.o: \
		../kernel/core/scheduler/tests/preemption_smoke.c \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/trap/trap_frame.h \
		../kernel/core/trap/trap_internal.h \
		../kernel/core/trap/user_trap_internal.h \
		../kernel/core/interrupt/interrupt_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_PREEMPTION_TEST_HARTS=4 \
		-DMINIRV_PREEMPTION_TEST_TIMER_DISABLED -c $< -o $@

$(BUILD_DIR)/syscall.o: ../kernel/core/syscall/syscall.c \
		../kernel/core/syscall/syscall_internal.h \
		include/boot_config.h \
		../kernel/core/arch/riscv/csr.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/include/api/core/syscall.h \
		../kernel/include/api/core/usercopy.h \
		../kernel/include/base/constants.h \
		../kernel/include/base/error.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/process.o: ../kernel/core/process/process.c \
		../kernel/core/process/process_internal.h \
		../kernel/core/scheduler/context.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/vm/vm_internal.h \
		include/boot_config.h \
		../kernel/core/arch/riscv/csr.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/include/api/core/memory.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/core/usercopy.h \
		../kernel/include/base/constants.h \
		../kernel/include/base/error.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/fork.o: ../kernel/core/process/fork.c \
		../kernel/core/process/process_internal.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/trap/user_trap_internal.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/io/process_io.h \
		../kernel/include/base/error.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/exec.o: ../kernel/core/process/exec.c \
		../kernel/core/process/exec_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/trap/user_trap_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/memory.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/core/syscall.h \
		../kernel/include/api/core/usercopy.h \
		../kernel/include/api/io/filesystem.h \
		../kernel/include/base/constants.h \
		../kernel/include/base/error.h \
		../user/include/limits.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/first_user.o: \
		../kernel/core/process/first_user.c \
		../kernel/core/process/first_user_internal.h \
		../kernel/core/process/exec_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/trap/user_trap_internal.h \
		../kernel/include/api/core/memory.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/io/process_io.h \
		../kernel/include/api/io/storage.h \
		../kernel/include/base/error.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/process_syscalls.o: \
		../kernel/core/process/process_syscalls.c \
		../kernel/core/process/exec_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/core/syscall.h \
		../kernel/include/base/error.h \
		../user/include/syscall_ids.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/process_kill_program.o: \
		../kernel/core/process/tests/process_kill_program.S | $(BUILD_DIR)
	$(CC) $(ASFLAGS) -c $< -o $@

PROCESS_KILL_TEST_SOURCE := \
	../kernel/core/process/tests/process_kill_smoke.c
PROCESS_KILL_TEST_HEADERS := \
	../kernel/core/process/exec_internal.h \
	../kernel/core/process/process_internal.h \
	../kernel/core/interrupt/interrupt_internal.h \
	../kernel/core/scheduler/scheduler_internal.h \
	../kernel/core/sync/sync_internal.h \
	../kernel/core/trap/trap_frame.h \
	../kernel/core/trap/user_trap_internal.h \
	../kernel/core/vm/vm_internal.h \
	../kernel/include/api/core/memory.h \
	../kernel/include/api/core/process.h \
	../kernel/include/api/core/scheduler.h \
	../kernel/include/api/core/syscall.h \
	../kernel/include/api/core/trap.h \
	../kernel/include/base/constants.h \
	../kernel/include/base/error.h

$(BUILD_DIR)/process_kill_smoke.o: \
		$(PROCESS_KILL_TEST_SOURCE) \
		$(PROCESS_KILL_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_PROCESS_KILL_TEST_HARTS=4 \
		-c $< -o $@

$(BUILD_DIR)/process_kill_negative.o: \
		$(PROCESS_KILL_TEST_SOURCE) \
		$(PROCESS_KILL_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_PROCESS_KILL_TEST_HARTS=4 \
		-DMINIRV_PROCESS_KILL_TEST_FORCE_FAILURE -c $< -o $@

$(BUILD_DIR)/process_kill_no_current.o: \
		$(PROCESS_KILL_TEST_SOURCE) \
		$(PROCESS_KILL_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_PROCESS_KILL_TEST_HARTS=4 \
		-DMINIRV_PROCESS_KILL_TEST_NO_CURRENT -c $< -o $@

$(BUILD_DIR)/process_kill_locked.o: \
		$(PROCESS_KILL_TEST_SOURCE) \
		$(PROCESS_KILL_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_PROCESS_KILL_TEST_HARTS=4 \
		-DMINIRV_PROCESS_KILL_TEST_LOCKED -c $< -o $@

$(BUILD_DIR)/fork_program.o: \
		../kernel/core/process/tests/fork_program.S | $(BUILD_DIR)
	$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/fork_process_io_double.o: \
		../kernel/core/process/tests/fork_process_io_double.c \
		../kernel/core/process/tests/fork_process_io_double.h \
		../kernel/include/api/core/memory.h \
		../kernel/include/api/io/process_io.h \
		../kernel/include/base/constants.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

FORK_TEST_SOURCE := ../kernel/core/process/tests/fork_smoke.c
FORK_TEST_HEADERS := \
	../kernel/core/process/process_internal.h \
	../kernel/core/process/tests/fork_process_io_double.h \
	../kernel/core/interrupt/interrupt_internal.h \
	../kernel/core/scheduler/scheduler_internal.h \
	../kernel/core/sync/sync_internal.h \
	../kernel/core/trap/trap_frame.h \
	../kernel/core/trap/trap_internal.h \
	../kernel/core/trap/user_trap_internal.h \
	../kernel/core/vm/vm_internal.h \
	../kernel/include/api/core/process.h \
	../kernel/include/api/core/scheduler.h \
	../kernel/include/api/core/syscall.h \
	../kernel/include/api/core/trap.h \
	../kernel/include/api/core/usercopy.h \
	../kernel/include/api/io/process_io.h \
	../kernel/include/base/constants.h \
	../kernel/include/base/error.h

$(BUILD_DIR)/fork_smoke.o: $(FORK_TEST_SOURCE) \
		$(FORK_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_FORK_TEST_HARTS=4 \
		-c $< -o $@

$(BUILD_DIR)/fork_negative.o: $(FORK_TEST_SOURCE) \
		$(FORK_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_FORK_TEST_HARTS=4 \
		-DMINIRV_FORK_TEST_FORCE_FAILURE -c $< -o $@

$(BUILD_DIR)/fork_io_failure.o: $(FORK_TEST_SOURCE) \
		$(FORK_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_FORK_TEST_HARTS=4 \
		-DMINIRV_FORK_TEST_IO_FAILURE -c $< -o $@

$(BUILD_DIR)/fork_trap_oom.o: $(FORK_TEST_SOURCE) \
		$(FORK_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_FORK_TEST_HARTS=4 \
		-DMINIRV_FORK_TEST_TRAP_OOM -c $< -o $@

$(BUILD_DIR)/fork_no_current.o: $(FORK_TEST_SOURCE) \
		$(FORK_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_FORK_TEST_HARTS=4 \
		-DMINIRV_FORK_TEST_NO_CURRENT -c $< -o $@

$(BUILD_DIR)/fork_locked.o: $(FORK_TEST_SOURCE) \
		$(FORK_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_FORK_TEST_HARTS=4 \
		-DMINIRV_FORK_TEST_LOCKED -c $< -o $@

$(BUILD_DIR)/exec_program.o: \
		../kernel/core/process/tests/exec_program.S | $(BUILD_DIR)
	$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/exec_vfs_double.o: \
		../kernel/core/process/tests/exec_vfs_double.c \
		../kernel/core/process/tests/exec_vfs_double.h \
		../kernel/include/api/io/filesystem.h \
		../kernel/include/base/constants.h \
		../kernel/include/base/error.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

EXEC_TEST_SOURCE := ../kernel/core/process/tests/exec_smoke.c
EXEC_TEST_HEADERS := \
	../kernel/core/process/exec_internal.h \
	../kernel/core/process/process_internal.h \
	../kernel/core/process/tests/exec_vfs_double.h \
	../kernel/core/process/tests/fork_process_io_double.h \
	../kernel/core/interrupt/interrupt_internal.h \
	../kernel/core/scheduler/scheduler_internal.h \
	../kernel/core/sync/sync_internal.h \
	../kernel/core/trap/user_trap_internal.h \
	../kernel/core/vm/vm_internal.h \
	../kernel/include/api/core/memory.h \
	../kernel/include/api/core/process.h \
	../kernel/include/api/core/scheduler.h \
	../kernel/include/api/core/syscall.h \
	../kernel/include/api/core/trap.h \
	../kernel/include/api/core/usercopy.h \
	../kernel/include/api/io/process_io.h \
	../kernel/include/base/constants.h \
	../kernel/include/base/error.h

$(BUILD_DIR)/exec_smoke.o: $(EXEC_TEST_SOURCE) \
		$(EXEC_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_EXEC_TEST_HARTS=4 \
		-c $< -o $@

$(BUILD_DIR)/exec_negative.o: $(EXEC_TEST_SOURCE) \
		$(EXEC_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_EXEC_TEST_HARTS=4 \
		-DMINIRV_EXEC_TEST_FORCE_FAILURE -c $< -o $@

$(BUILD_DIR)/exec_oom.o: $(EXEC_TEST_SOURCE) \
		$(EXEC_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_EXEC_TEST_HARTS=4 \
		-DMINIRV_EXEC_TEST_OOM -c $< -o $@

$(BUILD_DIR)/exec_no_current.o: $(EXEC_TEST_SOURCE) \
		$(EXEC_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_EXEC_TEST_HARTS=4 \
		-DMINIRV_EXEC_TEST_NO_CURRENT -c $< -o $@

$(BUILD_DIR)/exec_locked.o: $(EXEC_TEST_SOURCE) \
		$(EXEC_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_EXEC_TEST_HARTS=4 \
		-DMINIRV_EXEC_TEST_LOCKED -c $< -o $@

$(BUILD_DIR)/first_user_program.o: \
		../kernel/core/process/tests/first_user_program.S | $(BUILD_DIR)
	$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/first_user_storage_double.o: \
		../kernel/core/process/tests/first_user_storage_double.c \
		../kernel/core/process/tests/first_user_storage_double.h \
		../kernel/include/api/io/storage.h \
		../kernel/include/base/error.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

FIRST_USER_TEST_SOURCE := \
	../kernel/core/process/tests/first_user_smoke.c
FIRST_USER_TEST_HEADERS := \
	../kernel/core/process/exec_internal.h \
	../kernel/core/process/first_user_internal.h \
	../kernel/core/process/process_internal.h \
	../kernel/core/process/tests/exec_vfs_double.h \
	../kernel/core/process/tests/first_user_storage_double.h \
	../kernel/core/process/tests/fork_process_io_double.h \
	../kernel/core/interrupt/interrupt_internal.h \
	../kernel/core/scheduler/scheduler_internal.h \
	../kernel/core/sync/sync_internal.h \
	../kernel/core/trap/user_trap_internal.h \
	../kernel/core/vm/vm_internal.h \
	../kernel/include/api/core/memory.h \
	../kernel/include/api/core/process.h \
	../kernel/include/api/core/scheduler.h \
	../kernel/include/api/core/syscall.h \
	../kernel/include/api/core/trap.h \
	../kernel/include/api/core/usercopy.h \
	../kernel/include/base/constants.h \
	../kernel/include/base/error.h

$(BUILD_DIR)/first_user_smoke.o: $(FIRST_USER_TEST_SOURCE) \
		$(FIRST_USER_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_FIRST_USER_TEST_HARTS=4 \
		-c $< -o $@

$(BUILD_DIR)/first_user_negative.o: $(FIRST_USER_TEST_SOURCE) \
		$(FIRST_USER_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_FIRST_USER_TEST_HARTS=4 \
		-DMINIRV_FIRST_USER_TEST_FORCE_FAILURE -c $< -o $@

$(BUILD_DIR)/first_user_rollback.o: $(FIRST_USER_TEST_SOURCE) \
		$(FIRST_USER_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_FIRST_USER_TEST_HARTS=4 \
		-DMINIRV_FIRST_USER_TEST_ROLLBACK -c $< -o $@

$(BUILD_DIR)/first_user_duplicate.o: $(FIRST_USER_TEST_SOURCE) \
		$(FIRST_USER_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_FIRST_USER_TEST_HARTS=4 \
		-DMINIRV_FIRST_USER_TEST_DUPLICATE -c $< -o $@

$(BUILD_DIR)/first_user_locked.o: $(FIRST_USER_TEST_SOURCE) \
		$(FIRST_USER_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_FIRST_USER_TEST_HARTS=4 \
		-DMINIRV_FIRST_USER_TEST_LOCKED -c $< -o $@

$(BUILD_DIR)/first_user_current.o: $(FIRST_USER_TEST_SOURCE) \
		$(FIRST_USER_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_FIRST_USER_TEST_HARTS=4 \
		-DMINIRV_FIRST_USER_TEST_CURRENT -c $< -o $@

$(BUILD_DIR)/first_user_wrong_hart.o: $(FIRST_USER_TEST_SOURCE) \
		$(FIRST_USER_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_FIRST_USER_TEST_HARTS=4 \
		-DMINIRV_FIRST_USER_TEST_WRONG_HART -c $< -o $@

$(BUILD_DIR)/scheduler.o: ../kernel/core/scheduler/scheduler.c \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/scheduler/context.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/sync/sync_internal.h \
		include/boot_config.h \
		../kernel/core/arch/riscv/csr.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/core/scheduler.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/scheduler_context.o: \
		../kernel/core/scheduler/context_switch.S \
		../kernel/core/scheduler/context.h | $(BUILD_DIR)
	$(CC) $(ASFLAGS) -c $< -o $@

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
		../kernel/core/sync/sync_internal.h \
		include/linker_symbols.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_MEMORY_TEST_HARTS=4 -c $< -o $@

$(BUILD_DIR)/memory_negative.o: ../kernel/core/memory/tests/memory_smoke.c \
		../kernel/core/memory/memory_internal.h \
		../kernel/core/sync/sync_internal.h \
		include/linker_symbols.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_MEMORY_TEST_HARTS=4 \
		-DMINIRV_MEMORY_TEST_FORCE_FAILURE -c $< -o $@

$(BUILD_DIR)/memory_double_free.o: ../kernel/core/memory/tests/memory_smoke.c \
		../kernel/core/memory/memory_internal.h \
		../kernel/core/sync/sync_internal.h \
		include/linker_symbols.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_MEMORY_TEST_HARTS=4 \
		-DMINIRV_MEMORY_TEST_DOUBLE_FREE -c $< -o $@

$(BUILD_DIR)/vm_smoke.o: ../kernel/core/vm/tests/vm_smoke.c \
		../kernel/core/vm/vm_internal.h \
		../kernel/core/sync/sync_internal.h \
		include/linker_symbols.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_VM_TEST_HARTS=4 -c $< -o $@

$(BUILD_DIR)/vm_negative.o: ../kernel/core/vm/tests/vm_smoke.c \
		../kernel/core/vm/vm_internal.h \
		../kernel/core/sync/sync_internal.h \
		include/linker_symbols.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_VM_TEST_HARTS=4 \
		-DMINIRV_VM_TEST_FORCE_FAILURE -c $< -o $@

$(BUILD_DIR)/vm_clone_smoke.o: \
		../kernel/core/vm/tests/vm_clone_smoke.c \
		../kernel/core/vm/vm_internal.h \
		../kernel/core/sync/sync_internal.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_VM_CLONE_TEST_HARTS=4 \
		-c $< -o $@

$(BUILD_DIR)/vm_clone_negative.o: \
		../kernel/core/vm/tests/vm_clone_smoke.c \
		../kernel/core/vm/vm_internal.h \
		../kernel/core/sync/sync_internal.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_VM_CLONE_TEST_HARTS=4 \
		-DMINIRV_VM_CLONE_TEST_FORCE_FAILURE -c $< -o $@

$(BUILD_DIR)/sync_smoke.o: ../kernel/core/sync/tests/sync_smoke.c \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/arch/riscv/csr.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_SYNC_TEST_HARTS=4 -c $< -o $@

$(BUILD_DIR)/sync_negative.o: ../kernel/core/sync/tests/sync_smoke.c \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/arch/riscv/csr.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_SYNC_TEST_HARTS=4 \
		-DMINIRV_SYNC_TEST_FORCE_FAILURE -c $< -o $@

$(BUILD_DIR)/sync_double_acquire.o: \
		../kernel/core/sync/tests/sync_smoke.c \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/arch/riscv/csr.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_SYNC_TEST_HARTS=4 \
		-DMINIRV_SYNC_TEST_DOUBLE_ACQUIRE -c $< -o $@

$(BUILD_DIR)/sync_wrong_release.o: \
		../kernel/core/sync/tests/sync_smoke.c \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/arch/riscv/csr.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_SYNC_TEST_HARTS=4 \
		-DMINIRV_SYNC_TEST_WRONG_RELEASE -c $< -o $@

$(BUILD_DIR)/sleeplock_smoke.o: \
		../kernel/core/sync/tests/sleeplock_smoke.c \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/core/arch/riscv/csr.h \
		../kernel/include/api/core/memory.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/core/scheduler.h \
		../kernel/include/api/core/sync.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_SLEEPLOCK_TEST_HARTS=4 \
		-c $< -o $@

$(BUILD_DIR)/sleeplock_negative.o: \
		../kernel/core/sync/tests/sleeplock_smoke.c \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/core/arch/riscv/csr.h \
		../kernel/include/api/core/memory.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/core/scheduler.h \
		../kernel/include/api/core/sync.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_SLEEPLOCK_TEST_HARTS=4 \
		-DMINIRV_SLEEPLOCK_TEST_FORCE_FAILURE -c $< -o $@

$(BUILD_DIR)/sleeplock_uninitialized.o: \
		../kernel/core/sync/tests/sleeplock_smoke.c \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/core/arch/riscv/csr.h \
		../kernel/include/api/core/memory.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/core/scheduler.h \
		../kernel/include/api/core/sync.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_SLEEPLOCK_TEST_HARTS=4 \
		-DMINIRV_SLEEPLOCK_TEST_UNINITIALIZED -c $< -o $@

$(BUILD_DIR)/sleeplock_no_process.o: \
		../kernel/core/sync/tests/sleeplock_smoke.c \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/core/arch/riscv/csr.h \
		../kernel/include/api/core/memory.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/core/scheduler.h \
		../kernel/include/api/core/sync.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_SLEEPLOCK_TEST_HARTS=4 \
		-DMINIRV_SLEEPLOCK_TEST_NO_PROCESS -c $< -o $@

$(BUILD_DIR)/sleeplock_recursive.o: \
		../kernel/core/sync/tests/sleeplock_smoke.c \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/core/arch/riscv/csr.h \
		../kernel/include/api/core/memory.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/core/scheduler.h \
		../kernel/include/api/core/sync.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_SLEEPLOCK_TEST_HARTS=4 \
		-DMINIRV_SLEEPLOCK_TEST_RECURSIVE -c $< -o $@

$(BUILD_DIR)/sleeplock_unlocked_release.o: \
		../kernel/core/sync/tests/sleeplock_smoke.c \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/core/arch/riscv/csr.h \
		../kernel/include/api/core/memory.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/core/scheduler.h \
		../kernel/include/api/core/sync.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_SLEEPLOCK_TEST_HARTS=4 \
		-DMINIRV_SLEEPLOCK_TEST_UNLOCKED_RELEASE -c $< -o $@

$(BUILD_DIR)/sleeplock_wrong_owner.o: \
		../kernel/core/sync/tests/sleeplock_smoke.c \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/core/arch/riscv/csr.h \
		../kernel/include/api/core/memory.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/core/scheduler.h \
		../kernel/include/api/core/sync.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_SLEEPLOCK_TEST_HARTS=4 \
		-DMINIRV_SLEEPLOCK_TEST_WRONG_OWNER -c $< -o $@

$(BUILD_DIR)/sleeplock_with_spinlock.o: \
		../kernel/core/sync/tests/sleeplock_smoke.c \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/core/arch/riscv/csr.h \
		../kernel/include/api/core/memory.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/core/scheduler.h \
		../kernel/include/api/core/sync.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_SLEEPLOCK_TEST_HARTS=4 \
		-DMINIRV_SLEEPLOCK_TEST_WITH_SPINLOCK -c $< -o $@

$(BUILD_DIR)/interrupt_test_vector.o: \
		../kernel/core/interrupt/tests/interrupt_test_vector.S | \
		$(BUILD_DIR)
	$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/interrupt_smoke.o: \
		../kernel/core/interrupt/tests/interrupt_smoke.c \
		../kernel/core/interrupt/interrupt_internal.h \
		../kernel/core/interrupt/tests/interrupt_test_vector.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/arch/riscv/csr.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_INTERRUPT_TEST_HARTS=4 \
		-c $< -o $@

$(BUILD_DIR)/interrupt_negative.o: \
		../kernel/core/interrupt/tests/interrupt_smoke.c \
		../kernel/core/interrupt/interrupt_internal.h \
		../kernel/core/interrupt/tests/interrupt_test_vector.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/arch/riscv/csr.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_INTERRUPT_TEST_HARTS=4 \
		-DMINIRV_INTERRUPT_TEST_FORCE_FAILURE -c $< -o $@

$(BUILD_DIR)/interrupt_invalid_source.o: \
		../kernel/core/interrupt/tests/interrupt_smoke.c \
		../kernel/core/interrupt/interrupt_internal.h \
		../kernel/core/interrupt/tests/interrupt_test_vector.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/arch/riscv/csr.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_INTERRUPT_TEST_HARTS=4 \
		-DMINIRV_INTERRUPT_TEST_INVALID_SOURCE -c $< -o $@

$(BUILD_DIR)/interrupt_duplicate_handler.o: \
		../kernel/core/interrupt/tests/interrupt_smoke.c \
		../kernel/core/interrupt/interrupt_internal.h \
		../kernel/core/interrupt/tests/interrupt_test_vector.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/arch/riscv/csr.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_INTERRUPT_TEST_HARTS=4 \
		-DMINIRV_INTERRUPT_TEST_DUPLICATE_HANDLER -c $< -o $@

$(BUILD_DIR)/interrupt_late_handler.o: \
		../kernel/core/interrupt/tests/interrupt_smoke.c \
		../kernel/core/interrupt/interrupt_internal.h \
		../kernel/core/interrupt/tests/interrupt_test_vector.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/arch/riscv/csr.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_INTERRUPT_TEST_HARTS=4 \
		-DMINIRV_INTERRUPT_TEST_LATE_HANDLER -c $< -o $@

$(BUILD_DIR)/trap_register_probe.o: \
		../kernel/core/trap/tests/trap_register_probe.S | $(BUILD_DIR)
	$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/trap_smoke.o: \
		../kernel/core/trap/tests/trap_smoke.c \
		../kernel/core/trap/trap_internal.h \
		../kernel/core/trap/tests/trap_register_probe.h \
		../kernel/core/interrupt/interrupt_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/arch/riscv/csr.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_TRAP_TEST_HARTS=4 \
		-c $< -o $@

$(BUILD_DIR)/trap_negative.o: \
		../kernel/core/trap/tests/trap_smoke.c \
		../kernel/core/trap/trap_internal.h \
		../kernel/core/trap/tests/trap_register_probe.h \
		../kernel/core/interrupt/interrupt_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/arch/riscv/csr.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_TRAP_TEST_HARTS=4 \
		-DMINIRV_TRAP_TEST_FORCE_FAILURE -c $< -o $@

$(BUILD_DIR)/trap_illegal_instruction.o: \
		../kernel/core/trap/tests/trap_smoke.c \
		../kernel/core/trap/trap_internal.h \
		../kernel/core/trap/tests/trap_register_probe.h \
		../kernel/core/interrupt/interrupt_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/arch/riscv/csr.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_TRAP_TEST_HARTS=4 \
		-DMINIRV_TRAP_TEST_ILLEGAL_INSTRUCTION -c $< -o $@

$(BUILD_DIR)/syscall_smoke.o: \
		../kernel/core/syscall/tests/syscall_smoke.c \
		../kernel/core/syscall/syscall_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/syscall.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_SYSCALL_TEST_HARTS=4 \
		-c $< -o $@

$(BUILD_DIR)/syscall_negative.o: \
		../kernel/core/syscall/tests/syscall_smoke.c \
		../kernel/core/syscall/syscall_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/syscall.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_SYSCALL_TEST_HARTS=4 \
		-DMINIRV_SYSCALL_TEST_FORCE_FAILURE -c $< -o $@

$(BUILD_DIR)/syscall_uninitialized.o: \
		../kernel/core/syscall/tests/syscall_smoke.c \
		../kernel/core/syscall/syscall_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/syscall.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_SYSCALL_TEST_HARTS=4 \
		-DMINIRV_SYSCALL_TEST_UNINITIALIZED -c $< -o $@

$(BUILD_DIR)/syscall_no_context.o: \
		../kernel/core/syscall/tests/syscall_smoke.c \
		../kernel/core/syscall/syscall_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/syscall.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_SYSCALL_TEST_HARTS=4 \
		-DMINIRV_SYSCALL_TEST_NO_CONTEXT -c $< -o $@

$(BUILD_DIR)/syscall_reentrant.o: \
		../kernel/core/syscall/tests/syscall_smoke.c \
		../kernel/core/syscall/syscall_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/syscall.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_SYSCALL_TEST_HARTS=4 \
		-DMINIRV_SYSCALL_TEST_REENTRANT -c $< -o $@

$(BUILD_DIR)/process_smoke.o: \
		../kernel/core/process/tests/process_smoke.c \
		../kernel/core/process/process_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/process.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_PROCESS_TEST_HARTS=4 \
		-c $< -o $@

$(BUILD_DIR)/process_negative.o: \
		../kernel/core/process/tests/process_smoke.c \
		../kernel/core/process/process_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/process.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_PROCESS_TEST_HARTS=4 \
		-DMINIRV_PROCESS_TEST_FORCE_FAILURE -c $< -o $@

$(BUILD_DIR)/process_uninitialized.o: \
		../kernel/core/process/tests/process_smoke.c \
		../kernel/core/process/process_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/process.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_PROCESS_TEST_HARTS=4 \
		-DMINIRV_PROCESS_TEST_UNINITIALIZED -c $< -o $@

$(BUILD_DIR)/process_double_attach.o: \
		../kernel/core/process/tests/process_smoke.c \
		../kernel/core/process/process_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/process.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_PROCESS_TEST_HARTS=4 \
		-DMINIRV_PROCESS_TEST_DOUBLE_ATTACH -c $< -o $@

$(BUILD_DIR)/process_reap_running.o: \
		../kernel/core/process/tests/process_smoke.c \
		../kernel/core/process/process_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/process.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_PROCESS_TEST_HARTS=4 \
		-DMINIRV_PROCESS_TEST_REAP_RUNNING -c $< -o $@

$(BUILD_DIR)/process_invalid_sleep.o: \
		../kernel/core/process/tests/process_smoke.c \
		../kernel/core/process/process_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/process.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_PROCESS_TEST_HARTS=4 \
		-DMINIRV_PROCESS_TEST_INVALID_SLEEP -c $< -o $@

$(BUILD_DIR)/process_lifecycle_smoke.o: \
		../kernel/core/process/tests/process_lifecycle_smoke.c \
		../kernel/core/process/process_internal.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/memory.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/core/scheduler.h \
		../kernel/include/api/core/usercopy.h \
		../kernel/include/base/constants.h \
		../kernel/include/base/error.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) \
		-DMINIRV_PROCESS_LIFECYCLE_TEST_HARTS=4 \
		-c $< -o $@

$(BUILD_DIR)/process_lifecycle_negative.o: \
		../kernel/core/process/tests/process_lifecycle_smoke.c \
		../kernel/core/process/process_internal.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/memory.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/core/scheduler.h \
		../kernel/include/api/core/usercopy.h \
		../kernel/include/base/constants.h \
		../kernel/include/base/error.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) \
		-DMINIRV_PROCESS_LIFECYCLE_TEST_HARTS=4 \
		-DMINIRV_PROCESS_LIFECYCLE_TEST_FORCE_FAILURE \
		-c $< -o $@

$(BUILD_DIR)/process_lifecycle_sleep_without_lock.o: \
		../kernel/core/process/tests/process_lifecycle_smoke.c \
		../kernel/core/process/process_internal.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/memory.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/core/scheduler.h \
		../kernel/include/api/core/usercopy.h \
		../kernel/include/base/constants.h \
		../kernel/include/base/error.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) \
		-DMINIRV_PROCESS_LIFECYCLE_TEST_HARTS=4 \
		-DMINIRV_LIFECYCLE_TEST_SLEEP_WITHOUT_LOCK \
		-c $< -o $@

$(BUILD_DIR)/process_lifecycle_null_channel.o: \
		../kernel/core/process/tests/process_lifecycle_smoke.c \
		../kernel/core/process/process_internal.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/memory.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/core/scheduler.h \
		../kernel/include/api/core/usercopy.h \
		../kernel/include/base/constants.h \
		../kernel/include/base/error.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) \
		-DMINIRV_PROCESS_LIFECYCLE_TEST_HARTS=4 \
		-DMINIRV_LIFECYCLE_TEST_NULL_CHANNEL \
		-c $< -o $@

$(BUILD_DIR)/process_lifecycle_wait_with_lock.o: \
		../kernel/core/process/tests/process_lifecycle_smoke.c \
		../kernel/core/process/process_internal.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/memory.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/core/scheduler.h \
		../kernel/include/api/core/usercopy.h \
		../kernel/include/base/constants.h \
		../kernel/include/base/error.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) \
		-DMINIRV_PROCESS_LIFECYCLE_TEST_HARTS=4 \
		-DMINIRV_LIFECYCLE_TEST_WAIT_WITH_LOCK \
		-c $< -o $@

$(BUILD_DIR)/process_lifecycle_exit_with_lock.o: \
		../kernel/core/process/tests/process_lifecycle_smoke.c \
		../kernel/core/process/process_internal.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/memory.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/core/scheduler.h \
		../kernel/include/api/core/usercopy.h \
		../kernel/include/base/constants.h \
		../kernel/include/base/error.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) \
		-DMINIRV_PROCESS_LIFECYCLE_TEST_HARTS=4 \
		-DMINIRV_LIFECYCLE_TEST_EXIT_WITH_LOCK \
		-c $< -o $@

$(BUILD_DIR)/process_lifecycle_io_context.o: \
		../kernel/core/process/tests/process_lifecycle_smoke.c \
		../kernel/core/process/process_internal.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/memory.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/core/scheduler.h \
		../kernel/include/api/core/usercopy.h \
		../kernel/include/base/constants.h \
		../kernel/include/base/error.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) \
		-DMINIRV_PROCESS_LIFECYCLE_TEST_HARTS=4 \
		-DMINIRV_LIFECYCLE_TEST_IO_CONTEXT \
		-c $< -o $@

$(BUILD_DIR)/process_lifecycle_exit_with_child.o: \
		../kernel/core/process/tests/process_lifecycle_smoke.c \
		../kernel/core/process/process_internal.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/memory.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/core/scheduler.h \
		../kernel/include/api/core/usercopy.h \
		../kernel/include/base/constants.h \
		../kernel/include/base/error.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) \
		-DMINIRV_PROCESS_LIFECYCLE_TEST_HARTS=4 \
		-DMINIRV_LIFECYCLE_TEST_EXIT_WITH_CHILD \
		-c $< -o $@

PROCESS_REAPER_TEST_SOURCE := \
	../kernel/core/process/tests/process_reaper_smoke.c
PROCESS_REAPER_TEST_HEADERS := \
	../kernel/core/process/process_internal.h \
	../kernel/core/scheduler/scheduler_internal.h \
	../kernel/core/sync/sync_internal.h \
	../kernel/core/vm/vm_internal.h \
	../kernel/include/api/core/memory.h \
	../kernel/include/api/core/process.h \
	../kernel/include/api/core/scheduler.h \
	../kernel/include/api/core/usercopy.h \
	../kernel/include/base/constants.h \
	../kernel/include/base/error.h

$(BUILD_DIR)/process_reaper_smoke.o: \
		$(PROCESS_REAPER_TEST_SOURCE) \
		$(PROCESS_REAPER_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_PROCESS_REAPER_TEST_HARTS=4 \
		-c $< -o $@

$(BUILD_DIR)/process_reaper_negative.o: \
		$(PROCESS_REAPER_TEST_SOURCE) \
		$(PROCESS_REAPER_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_PROCESS_REAPER_TEST_HARTS=4 \
		-DMINIRV_REAPER_TEST_FORCE_FAILURE -c $< -o $@

$(BUILD_DIR)/process_reaper_exit.o: \
		$(PROCESS_REAPER_TEST_SOURCE) \
		$(PROCESS_REAPER_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_PROCESS_REAPER_TEST_HARTS=4 \
		-DMINIRV_REAPER_TEST_EXIT -c $< -o $@

$(BUILD_DIR)/process_reaper_duplicate.o: \
		$(PROCESS_REAPER_TEST_SOURCE) \
		$(PROCESS_REAPER_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_PROCESS_REAPER_TEST_HARTS=4 \
		-DMINIRV_REAPER_TEST_DUPLICATE -c $< -o $@

$(BUILD_DIR)/process_reaper_invalid.o: \
		$(PROCESS_REAPER_TEST_SOURCE) \
		$(PROCESS_REAPER_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_PROCESS_REAPER_TEST_HARTS=4 \
		-DMINIRV_REAPER_TEST_INVALID -c $< -o $@

$(BUILD_DIR)/process_reaper_locked.o: \
		$(PROCESS_REAPER_TEST_SOURCE) \
		$(PROCESS_REAPER_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_PROCESS_REAPER_TEST_HARTS=4 \
		-DMINIRV_REAPER_TEST_LOCKED -c $< -o $@

$(BUILD_DIR)/scheduler_test_context_probe.o: \
		../kernel/core/scheduler/tests/context_probe.S \
		../kernel/core/scheduler/tests/scheduler_test.h \
		../kernel/include/api/core/scheduler.h | $(BUILD_DIR)
	$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/scheduler_smoke.o: \
		../kernel/core/scheduler/tests/scheduler_smoke.c \
		../kernel/core/scheduler/tests/scheduler_test.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/core/scheduler.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_SCHEDULER_TEST_HARTS=4 \
		-c $< -o $@

$(BUILD_DIR)/scheduler_negative.o: \
		../kernel/core/scheduler/tests/scheduler_smoke.c \
		../kernel/core/scheduler/tests/scheduler_test.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/core/scheduler.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_SCHEDULER_TEST_HARTS=4 \
		-DMINIRV_SCHEDULER_TEST_FORCE_FAILURE -c $< -o $@

$(BUILD_DIR)/scheduler_uninitialized.o: \
		../kernel/core/scheduler/tests/scheduler_smoke.c \
		../kernel/core/scheduler/tests/scheduler_test.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/core/scheduler.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_SCHEDULER_TEST_HARTS=4 \
		-DMINIRV_SCHEDULER_TEST_UNINITIALIZED -c $< -o $@

$(BUILD_DIR)/scheduler_unprepared.o: \
		../kernel/core/scheduler/tests/scheduler_smoke.c \
		../kernel/core/scheduler/tests/scheduler_test.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/core/scheduler.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_SCHEDULER_TEST_HARTS=4 \
		-DMINIRV_SCHEDULER_TEST_UNPREPARED -c $< -o $@

$(BUILD_DIR)/scheduler_no_current.o: \
		../kernel/core/scheduler/tests/scheduler_smoke.c \
		../kernel/core/scheduler/tests/scheduler_test.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/core/scheduler.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_SCHEDULER_TEST_HARTS=4 \
		-DMINIRV_SCHEDULER_TEST_NO_CURRENT -c $< -o $@

$(BUILD_DIR)/scheduler_locked_yield.o: \
		../kernel/core/scheduler/tests/scheduler_smoke.c \
		../kernel/core/scheduler/tests/scheduler_test.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/core/scheduler.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_SCHEDULER_TEST_HARTS=4 \
		-DMINIRV_SCHEDULER_TEST_LOCKED_YIELD -c $< -o $@

$(BUILD_DIR)/scheduler_returned_entry.o: \
		../kernel/core/scheduler/tests/scheduler_smoke.c \
		../kernel/core/scheduler/tests/scheduler_test.h \
		../kernel/core/scheduler/scheduler_internal.h \
		../kernel/core/process/process_internal.h \
		../kernel/core/sync/sync_internal.h \
		../kernel/core/vm/vm_internal.h \
		../kernel/include/api/core/process.h \
		../kernel/include/api/core/scheduler.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DMINIRV_SCHEDULER_TEST_HARTS=4 \
		-DMINIRV_SCHEDULER_TEST_RETURNED_ENTRY -c $< -o $@

$(PRODUCTION_ELF): $(BUILD_DIR)/entry.o $(BUILD_DIR)/kernel_main.o \
		$(BUILD_DIR)/observability.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/sleeplock.o \
		$(BUILD_DIR)/klog.o \
		$(BUILD_DIR)/interrupt.o \
		$(BUILD_DIR)/kernel_trap_vector.o $(BUILD_DIR)/trap.o \
		$(BUILD_DIR)/user_trap.o \
		$(BUILD_DIR)/user_trap_vector.o \
		$(BUILD_DIR)/syscall.o $(BUILD_DIR)/process.o \
		$(BUILD_DIR)/fork.o $(BUILD_DIR)/exec.o \
		$(BUILD_DIR)/first_user.o \
		$(BUILD_DIR)/process_syscalls.o \
		$(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(IO_OBJECTS) \
		linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/kernel_main.o \
		$(BUILD_DIR)/observability.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/sleeplock.o \
		$(BUILD_DIR)/klog.o \
		$(BUILD_DIR)/interrupt.o \
		$(BUILD_DIR)/kernel_trap_vector.o \
		$(BUILD_DIR)/trap.o $(BUILD_DIR)/user_trap.o \
		$(BUILD_DIR)/user_trap_vector.o \
		$(BUILD_DIR)/syscall.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/fork.o \
		$(BUILD_DIR)/exec.o \
		$(BUILD_DIR)/first_user.o \
		$(BUILD_DIR)/process_syscalls.o \
		$(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(IO_OBJECTS) -o $@

$(SMOKE_ELF): $(BUILD_DIR)/entry.o $(BUILD_DIR)/boot_smoke.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/boot_smoke.o -o $@

$(NEGATIVE_ELF): $(BUILD_DIR)/entry.o $(BUILD_DIR)/boot_negative.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/boot_negative.o -o $@

$(MEMORY_SMOKE_ELF): $(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/memory_smoke.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/memory_smoke.o -o $@

$(MEMORY_NEGATIVE_ELF): $(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/memory_negative.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/memory_negative.o -o $@

$(MEMORY_DOUBLE_FREE_ELF): $(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/memory_double_free.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/memory_double_free.o -o $@

$(VM_SMOKE_ELF): $(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/vm_smoke.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/vm_smoke.o -o $@

$(VM_NEGATIVE_ELF): $(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/vm_negative.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/vm_negative.o -o $@

$(VM_CLONE_SMOKE_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/vm_clone_smoke.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/vm_clone_smoke.o -o $@

$(VM_CLONE_NEGATIVE_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/vm_clone_negative.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/vm_clone_negative.o -o $@

$(SYNC_SMOKE_ELF): $(BUILD_DIR)/entry.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/sync_smoke.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/sync_smoke.o -o $@

$(SYNC_NEGATIVE_ELF): $(BUILD_DIR)/entry.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/sync_negative.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/sync_negative.o -o $@

$(SYNC_DOUBLE_ACQUIRE_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/sync_double_acquire.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/sync_double_acquire.o -o $@

$(SYNC_WRONG_RELEASE_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/sync_wrong_release.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/sync_wrong_release.o -o $@

$(SLEEPLOCK_SMOKE_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/sleeplock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/sleeplock_smoke.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/sleeplock.o $(BUILD_DIR)/process.o \
		$(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/sleeplock_smoke.o -o $@

$(SLEEPLOCK_NEGATIVE_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/sleeplock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/sleeplock_negative.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/sleeplock.o $(BUILD_DIR)/process.o \
		$(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/sleeplock_negative.o -o $@

$(SLEEPLOCK_UNINITIALIZED_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/sleeplock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/sleeplock_uninitialized.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/sleeplock.o $(BUILD_DIR)/process.o \
		$(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/sleeplock_uninitialized.o -o $@

$(SLEEPLOCK_NO_PROCESS_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/sleeplock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/sleeplock_no_process.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/sleeplock.o $(BUILD_DIR)/process.o \
		$(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/sleeplock_no_process.o -o $@

$(SLEEPLOCK_RECURSIVE_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/sleeplock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/sleeplock_recursive.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/sleeplock.o $(BUILD_DIR)/process.o \
		$(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/sleeplock_recursive.o -o $@

$(SLEEPLOCK_UNLOCKED_RELEASE_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/sleeplock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/sleeplock_unlocked_release.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/sleeplock.o $(BUILD_DIR)/process.o \
		$(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/sleeplock_unlocked_release.o -o $@

$(SLEEPLOCK_WRONG_OWNER_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/sleeplock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/sleeplock_wrong_owner.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/sleeplock.o $(BUILD_DIR)/process.o \
		$(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/sleeplock_wrong_owner.o -o $@

$(SLEEPLOCK_WITH_SPINLOCK_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/sleeplock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/sleeplock_with_spinlock.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/sleeplock.o $(BUILD_DIR)/process.o \
		$(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/sleeplock_with_spinlock.o -o $@

$(INTERRUPT_SMOKE_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/interrupt.o \
		$(BUILD_DIR)/interrupt_test_vector.o \
		$(BUILD_DIR)/interrupt_smoke.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/interrupt.o \
		$(BUILD_DIR)/interrupt_test_vector.o \
		$(BUILD_DIR)/interrupt_smoke.o -o $@

$(INTERRUPT_NEGATIVE_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/interrupt.o \
		$(BUILD_DIR)/interrupt_test_vector.o \
		$(BUILD_DIR)/interrupt_negative.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/interrupt.o \
		$(BUILD_DIR)/interrupt_test_vector.o \
		$(BUILD_DIR)/interrupt_negative.o -o $@

$(INTERRUPT_INVALID_SOURCE_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/interrupt.o \
		$(BUILD_DIR)/interrupt_test_vector.o \
		$(BUILD_DIR)/interrupt_invalid_source.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/interrupt.o \
		$(BUILD_DIR)/interrupt_test_vector.o \
		$(BUILD_DIR)/interrupt_invalid_source.o -o $@

$(INTERRUPT_DUPLICATE_HANDLER_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/interrupt.o \
		$(BUILD_DIR)/interrupt_test_vector.o \
		$(BUILD_DIR)/interrupt_duplicate_handler.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/interrupt.o \
		$(BUILD_DIR)/interrupt_test_vector.o \
		$(BUILD_DIR)/interrupt_duplicate_handler.o -o $@

$(INTERRUPT_LATE_HANDLER_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/interrupt.o \
		$(BUILD_DIR)/interrupt_test_vector.o \
		$(BUILD_DIR)/interrupt_late_handler.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/interrupt.o \
		$(BUILD_DIR)/interrupt_test_vector.o \
		$(BUILD_DIR)/interrupt_late_handler.o -o $@

$(KLOG_SMOKE_ELF): $(KLOG_COMMON_OBJECTS) \
		$(BUILD_DIR)/klog_smoke.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(KLOG_COMMON_OBJECTS) \
		$(BUILD_DIR)/klog_smoke.o -o $@

$(KLOG_NEGATIVE_ELF): $(KLOG_COMMON_OBJECTS) \
		$(BUILD_DIR)/klog_negative.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(KLOG_COMMON_OBJECTS) \
		$(BUILD_DIR)/klog_negative.o -o $@

$(KLOG_DUPLICATE_INIT_ELF): $(KLOG_COMMON_OBJECTS) \
		$(BUILD_DIR)/klog_duplicate_init.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(KLOG_COMMON_OBJECTS) \
		$(BUILD_DIR)/klog_duplicate_init.o -o $@

$(KLOG_INVALID_LEVEL_ELF): $(KLOG_COMMON_OBJECTS) \
		$(BUILD_DIR)/klog_invalid_level.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(KLOG_COMMON_OBJECTS) \
		$(BUILD_DIR)/klog_invalid_level.o -o $@

$(KLOG_UNINITIALIZED_ELF): $(KLOG_COMMON_OBJECTS) \
		$(BUILD_DIR)/klog_uninitialized.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(KLOG_COMMON_OBJECTS) \
		$(BUILD_DIR)/klog_uninitialized.o -o $@

$(KLOG_PANIC_LOCKED_ELF): $(KLOG_COMMON_OBJECTS) \
		$(BUILD_DIR)/klog_panic_locked.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(KLOG_COMMON_OBJECTS) \
		$(BUILD_DIR)/klog_panic_locked.o -o $@

$(TRAP_SMOKE_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/interrupt.o \
		$(BUILD_DIR)/kernel_trap_vector.o $(BUILD_DIR)/trap.o \
		$(BUILD_DIR)/trap_register_probe.o \
		$(BUILD_DIR)/trap_smoke.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/interrupt.o \
		$(BUILD_DIR)/kernel_trap_vector.o $(BUILD_DIR)/trap.o \
		$(BUILD_DIR)/trap_register_probe.o \
		$(BUILD_DIR)/trap_smoke.o -o $@

$(TRAP_NEGATIVE_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/interrupt.o \
		$(BUILD_DIR)/kernel_trap_vector.o $(BUILD_DIR)/trap.o \
		$(BUILD_DIR)/trap_register_probe.o \
		$(BUILD_DIR)/trap_negative.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/interrupt.o \
		$(BUILD_DIR)/kernel_trap_vector.o $(BUILD_DIR)/trap.o \
		$(BUILD_DIR)/trap_register_probe.o \
		$(BUILD_DIR)/trap_negative.o -o $@

$(TRAP_ILLEGAL_INSTRUCTION_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/interrupt.o \
		$(BUILD_DIR)/kernel_trap_vector.o $(BUILD_DIR)/trap.o \
		$(BUILD_DIR)/trap_register_probe.o \
		$(BUILD_DIR)/trap_illegal_instruction.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/interrupt.o \
		$(BUILD_DIR)/kernel_trap_vector.o $(BUILD_DIR)/trap.o \
		$(BUILD_DIR)/trap_register_probe.o \
		$(BUILD_DIR)/trap_illegal_instruction.o -o $@

$(SYSCALL_SMOKE_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/syscall.o \
		$(BUILD_DIR)/syscall_smoke.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/syscall.o \
		$(BUILD_DIR)/syscall_smoke.o -o $@

$(SYSCALL_NEGATIVE_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/syscall.o \
		$(BUILD_DIR)/syscall_negative.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/syscall.o \
		$(BUILD_DIR)/syscall_negative.o -o $@

$(SYSCALL_UNINITIALIZED_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/syscall.o \
		$(BUILD_DIR)/syscall_uninitialized.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/syscall.o \
		$(BUILD_DIR)/syscall_uninitialized.o -o $@

$(SYSCALL_NO_CONTEXT_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/syscall.o \
		$(BUILD_DIR)/syscall_no_context.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/syscall.o \
		$(BUILD_DIR)/syscall_no_context.o -o $@

$(SYSCALL_REENTRANT_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/syscall.o \
		$(BUILD_DIR)/syscall_reentrant.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/syscall.o \
		$(BUILD_DIR)/syscall_reentrant.o -o $@

$(PROCESS_SMOKE_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/process.o \
		$(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/process_smoke.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/process_smoke.o -o $@

$(PROCESS_NEGATIVE_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/process.o \
		$(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/process_negative.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/process_negative.o -o $@

$(PROCESS_UNINITIALIZED_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/process.o \
		$(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/process_uninitialized.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/process_uninitialized.o -o $@

$(PROCESS_DOUBLE_ATTACH_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/process.o \
		$(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/process_double_attach.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/process_double_attach.o -o $@

$(PROCESS_REAP_RUNNING_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/process.o \
		$(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/process_reap_running.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/process_reap_running.o -o $@

$(PROCESS_INVALID_SLEEP_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/process.o \
		$(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/process_invalid_sleep.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/process_invalid_sleep.o -o $@

$(PROCESS_LIFECYCLE_SMOKE_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/process.o \
		$(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/process_lifecycle_smoke.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/process_lifecycle_smoke.o -o $@

$(PROCESS_LIFECYCLE_NEGATIVE_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/process.o \
		$(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/process_lifecycle_negative.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/process_lifecycle_negative.o -o $@

$(PROCESS_LIFECYCLE_SLEEP_WITHOUT_LOCK_ELF): \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/process_lifecycle_sleep_without_lock.o \
		linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/process_lifecycle_sleep_without_lock.o \
		-o $@

$(PROCESS_LIFECYCLE_NULL_CHANNEL_ELF): \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/process_lifecycle_null_channel.o \
		linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/process_lifecycle_null_channel.o \
		-o $@

$(PROCESS_LIFECYCLE_WAIT_WITH_LOCK_ELF): \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/process_lifecycle_wait_with_lock.o \
		linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/process_lifecycle_wait_with_lock.o \
		-o $@

$(PROCESS_LIFECYCLE_EXIT_WITH_LOCK_ELF): \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/process_lifecycle_exit_with_lock.o \
		linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/process_lifecycle_exit_with_lock.o \
		-o $@

$(PROCESS_LIFECYCLE_IO_CONTEXT_ELF): \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/process_lifecycle_io_context.o \
		linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/process_lifecycle_io_context.o \
		-o $@

$(PROCESS_LIFECYCLE_EXIT_WITH_CHILD_ELF): \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/process_lifecycle_exit_with_child.o \
		linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/process_lifecycle_exit_with_child.o \
		-o $@

PROCESS_REAPER_COMMON_OBJECTS := \
	$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
	$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
	$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
	$(BUILD_DIR)/scheduler_context.o

$(PROCESS_REAPER_SMOKE_ELF): $(PROCESS_REAPER_COMMON_OBJECTS) \
		$(BUILD_DIR)/process_reaper_smoke.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(PROCESS_REAPER_COMMON_OBJECTS) \
		$(BUILD_DIR)/process_reaper_smoke.o -o $@

$(PROCESS_REAPER_NEGATIVE_ELF): $(PROCESS_REAPER_COMMON_OBJECTS) \
		$(BUILD_DIR)/process_reaper_negative.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(PROCESS_REAPER_COMMON_OBJECTS) \
		$(BUILD_DIR)/process_reaper_negative.o -o $@

$(PROCESS_REAPER_EXIT_ELF): $(PROCESS_REAPER_COMMON_OBJECTS) \
		$(BUILD_DIR)/process_reaper_exit.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(PROCESS_REAPER_COMMON_OBJECTS) \
		$(BUILD_DIR)/process_reaper_exit.o -o $@

$(PROCESS_REAPER_DUPLICATE_ELF): $(PROCESS_REAPER_COMMON_OBJECTS) \
		$(BUILD_DIR)/process_reaper_duplicate.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(PROCESS_REAPER_COMMON_OBJECTS) \
		$(BUILD_DIR)/process_reaper_duplicate.o -o $@

$(PROCESS_REAPER_INVALID_ELF): $(PROCESS_REAPER_COMMON_OBJECTS) \
		$(BUILD_DIR)/process_reaper_invalid.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(PROCESS_REAPER_COMMON_OBJECTS) \
		$(BUILD_DIR)/process_reaper_invalid.o -o $@

$(PROCESS_REAPER_LOCKED_ELF): $(PROCESS_REAPER_COMMON_OBJECTS) \
		$(BUILD_DIR)/process_reaper_locked.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(PROCESS_REAPER_COMMON_OBJECTS) \
		$(BUILD_DIR)/process_reaper_locked.o -o $@

$(SCHEDULER_SMOKE_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/process.o \
		$(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/scheduler_test_context_probe.o \
		$(BUILD_DIR)/scheduler_smoke.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/scheduler_test_context_probe.o \
		$(BUILD_DIR)/scheduler_smoke.o -o $@

$(SCHEDULER_NEGATIVE_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/process.o \
		$(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/scheduler_test_context_probe.o \
		$(BUILD_DIR)/scheduler_negative.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/scheduler_test_context_probe.o \
		$(BUILD_DIR)/scheduler_negative.o -o $@

$(SCHEDULER_UNINITIALIZED_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/process.o \
		$(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/scheduler_test_context_probe.o \
		$(BUILD_DIR)/scheduler_uninitialized.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/scheduler_test_context_probe.o \
		$(BUILD_DIR)/scheduler_uninitialized.o -o $@

$(SCHEDULER_UNPREPARED_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/process.o \
		$(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/scheduler_test_context_probe.o \
		$(BUILD_DIR)/scheduler_unprepared.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/scheduler_test_context_probe.o \
		$(BUILD_DIR)/scheduler_unprepared.o -o $@

$(SCHEDULER_NO_CURRENT_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/process.o \
		$(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/scheduler_test_context_probe.o \
		$(BUILD_DIR)/scheduler_no_current.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/scheduler_test_context_probe.o \
		$(BUILD_DIR)/scheduler_no_current.o -o $@

$(SCHEDULER_LOCKED_YIELD_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/process.o \
		$(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/scheduler_test_context_probe.o \
		$(BUILD_DIR)/scheduler_locked_yield.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/scheduler_test_context_probe.o \
		$(BUILD_DIR)/scheduler_locked_yield.o -o $@

$(SCHEDULER_RETURNED_ENTRY_ELF): $(BUILD_DIR)/entry.o \
		$(BUILD_DIR)/memory.o $(BUILD_DIR)/vm.o \
		$(BUILD_DIR)/spinlock.o $(BUILD_DIR)/process.o \
		$(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/scheduler_test_context_probe.o \
		$(BUILD_DIR)/scheduler_returned_entry.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(BUILD_DIR)/entry.o $(BUILD_DIR)/memory.o \
		$(BUILD_DIR)/vm.o $(BUILD_DIR)/spinlock.o \
		$(BUILD_DIR)/process.o $(BUILD_DIR)/scheduler.o \
		$(BUILD_DIR)/scheduler_context.o \
		$(BUILD_DIR)/scheduler_test_context_probe.o \
		$(BUILD_DIR)/scheduler_returned_entry.o -o $@

$(USER_TRAP_SMOKE_ELF): $(USER_TRAP_COMMON_OBJECTS) \
		$(BUILD_DIR)/user_trap_smoke.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(USER_TRAP_COMMON_OBJECTS) \
		$(BUILD_DIR)/user_trap_smoke.o -o $@

$(USER_TRAP_NEGATIVE_ELF): $(USER_TRAP_COMMON_OBJECTS) \
		$(BUILD_DIR)/user_trap_negative.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(USER_TRAP_COMMON_OBJECTS) \
		$(BUILD_DIR)/user_trap_negative.o -o $@

$(USER_TRAP_NO_CURRENT_ELF): $(USER_TRAP_COMMON_OBJECTS) \
		$(BUILD_DIR)/user_trap_no_current.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(USER_TRAP_COMMON_OBJECTS) \
		$(BUILD_DIR)/user_trap_no_current.o -o $@

$(USER_TRAP_UNPREPARED_ELF): $(USER_TRAP_COMMON_OBJECTS) \
		$(BUILD_DIR)/user_trap_unprepared.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(USER_TRAP_COMMON_OBJECTS) \
		$(BUILD_DIR)/user_trap_unprepared.o -o $@

$(USER_TRAP_INVALID_RETURN_ELF): \
		$(USER_TRAP_COMMON_OBJECTS) \
		$(BUILD_DIR)/user_trap_invalid_return.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(USER_TRAP_COMMON_OBJECTS) \
		$(BUILD_DIR)/user_trap_invalid_return.o -o $@

$(USER_TRAP_ILLEGAL_INSTRUCTION_ELF): \
		$(USER_TRAP_COMMON_OBJECTS) \
		$(BUILD_DIR)/user_trap_illegal_instruction.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(USER_TRAP_COMMON_OBJECTS) \
		$(BUILD_DIR)/user_trap_illegal_instruction.o -o $@

$(PREEMPTION_SMOKE_ELF): $(PREEMPTION_COMMON_OBJECTS) \
		$(BUILD_DIR)/preemption_smoke.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(PREEMPTION_COMMON_OBJECTS) \
		$(BUILD_DIR)/preemption_smoke.o -o $@

$(PREEMPTION_NEGATIVE_ELF): $(PREEMPTION_COMMON_OBJECTS) \
		$(BUILD_DIR)/preemption_negative.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(PREEMPTION_COMMON_OBJECTS) \
		$(BUILD_DIR)/preemption_negative.o -o $@

$(PREEMPTION_NO_CURRENT_ELF): $(PREEMPTION_COMMON_OBJECTS) \
		$(BUILD_DIR)/preemption_no_current.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(PREEMPTION_COMMON_OBJECTS) \
		$(BUILD_DIR)/preemption_no_current.o -o $@

$(PREEMPTION_ENABLED_INTERRUPTS_ELF): \
		$(PREEMPTION_COMMON_OBJECTS) \
		$(BUILD_DIR)/preemption_enabled_interrupts.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(PREEMPTION_COMMON_OBJECTS) \
		$(BUILD_DIR)/preemption_enabled_interrupts.o -o $@

$(PREEMPTION_ATTACHED_CONTEXT_ELF): \
		$(PREEMPTION_COMMON_OBJECTS) \
		$(BUILD_DIR)/preemption_attached_context.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(PREEMPTION_COMMON_OBJECTS) \
		$(BUILD_DIR)/preemption_attached_context.o -o $@

$(PREEMPTION_TIMER_DISABLED_ELF): \
		$(PREEMPTION_COMMON_OBJECTS) \
		$(BUILD_DIR)/preemption_timer_disabled.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(PREEMPTION_COMMON_OBJECTS) \
		$(BUILD_DIR)/preemption_timer_disabled.o -o $@

$(PROCESS_KILL_SMOKE_ELF): $(PROCESS_KILL_COMMON_OBJECTS) \
		$(BUILD_DIR)/process_kill_smoke.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(PROCESS_KILL_COMMON_OBJECTS) \
		$(BUILD_DIR)/process_kill_smoke.o -o $@

$(PROCESS_KILL_NEGATIVE_ELF): $(PROCESS_KILL_COMMON_OBJECTS) \
		$(BUILD_DIR)/process_kill_negative.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(PROCESS_KILL_COMMON_OBJECTS) \
		$(BUILD_DIR)/process_kill_negative.o -o $@

$(PROCESS_KILL_NO_CURRENT_ELF): $(PROCESS_KILL_COMMON_OBJECTS) \
		$(BUILD_DIR)/process_kill_no_current.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(PROCESS_KILL_COMMON_OBJECTS) \
		$(BUILD_DIR)/process_kill_no_current.o -o $@

$(PROCESS_KILL_LOCKED_ELF): $(PROCESS_KILL_COMMON_OBJECTS) \
		$(BUILD_DIR)/process_kill_locked.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(PROCESS_KILL_COMMON_OBJECTS) \
		$(BUILD_DIR)/process_kill_locked.o -o $@

$(FORK_SMOKE_ELF): $(FORK_COMMON_OBJECTS) \
		$(BUILD_DIR)/fork_smoke.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(FORK_COMMON_OBJECTS) \
		$(BUILD_DIR)/fork_smoke.o -o $@

$(FORK_NEGATIVE_ELF): $(FORK_COMMON_OBJECTS) \
		$(BUILD_DIR)/fork_negative.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(FORK_COMMON_OBJECTS) \
		$(BUILD_DIR)/fork_negative.o -o $@

$(FORK_IO_FAILURE_ELF): $(FORK_COMMON_OBJECTS) \
		$(BUILD_DIR)/fork_io_failure.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(FORK_COMMON_OBJECTS) \
		$(BUILD_DIR)/fork_io_failure.o -o $@

$(FORK_TRAP_OOM_ELF): $(FORK_COMMON_OBJECTS) \
		$(BUILD_DIR)/fork_trap_oom.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(FORK_COMMON_OBJECTS) \
		$(BUILD_DIR)/fork_trap_oom.o -o $@

$(FORK_NO_CURRENT_ELF): $(FORK_COMMON_OBJECTS) \
		$(BUILD_DIR)/fork_no_current.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(FORK_COMMON_OBJECTS) \
		$(BUILD_DIR)/fork_no_current.o -o $@

$(FORK_LOCKED_ELF): $(FORK_COMMON_OBJECTS) \
		$(BUILD_DIR)/fork_locked.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(FORK_COMMON_OBJECTS) \
		$(BUILD_DIR)/fork_locked.o -o $@

$(EXEC_SMOKE_ELF): $(EXEC_COMMON_OBJECTS) \
		$(BUILD_DIR)/exec_smoke.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(EXEC_COMMON_OBJECTS) \
		$(BUILD_DIR)/exec_smoke.o -o $@

$(EXEC_NEGATIVE_ELF): $(EXEC_COMMON_OBJECTS) \
		$(BUILD_DIR)/exec_negative.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(EXEC_COMMON_OBJECTS) \
		$(BUILD_DIR)/exec_negative.o -o $@

$(EXEC_OOM_ELF): $(EXEC_COMMON_OBJECTS) \
		$(BUILD_DIR)/exec_oom.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(EXEC_COMMON_OBJECTS) \
		$(BUILD_DIR)/exec_oom.o -o $@

$(EXEC_NO_CURRENT_ELF): $(EXEC_COMMON_OBJECTS) \
		$(BUILD_DIR)/exec_no_current.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(EXEC_COMMON_OBJECTS) \
		$(BUILD_DIR)/exec_no_current.o -o $@

$(EXEC_LOCKED_ELF): $(EXEC_COMMON_OBJECTS) \
		$(BUILD_DIR)/exec_locked.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(EXEC_COMMON_OBJECTS) \
		$(BUILD_DIR)/exec_locked.o -o $@

$(FIRST_USER_SMOKE_ELF): $(FIRST_USER_COMMON_OBJECTS) \
		$(BUILD_DIR)/first_user_smoke.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(FIRST_USER_COMMON_OBJECTS) \
		$(BUILD_DIR)/first_user_smoke.o -o $@

$(FIRST_USER_NEGATIVE_ELF): $(FIRST_USER_COMMON_OBJECTS) \
		$(BUILD_DIR)/first_user_negative.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(FIRST_USER_COMMON_OBJECTS) \
		$(BUILD_DIR)/first_user_negative.o -o $@

$(FIRST_USER_ROLLBACK_ELF): $(FIRST_USER_COMMON_OBJECTS) \
		$(BUILD_DIR)/first_user_rollback.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(FIRST_USER_COMMON_OBJECTS) \
		$(BUILD_DIR)/first_user_rollback.o -o $@

$(FIRST_USER_DUPLICATE_ELF): $(FIRST_USER_COMMON_OBJECTS) \
		$(BUILD_DIR)/first_user_duplicate.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(FIRST_USER_COMMON_OBJECTS) \
		$(BUILD_DIR)/first_user_duplicate.o -o $@

$(FIRST_USER_LOCKED_ELF): $(FIRST_USER_COMMON_OBJECTS) \
		$(BUILD_DIR)/first_user_locked.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(FIRST_USER_COMMON_OBJECTS) \
		$(BUILD_DIR)/first_user_locked.o -o $@

$(FIRST_USER_CURRENT_ELF): $(FIRST_USER_COMMON_OBJECTS) \
		$(BUILD_DIR)/first_user_current.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(FIRST_USER_COMMON_OBJECTS) \
		$(BUILD_DIR)/first_user_current.o -o $@

$(FIRST_USER_WRONG_HART_ELF): $(FIRST_USER_COMMON_OBJECTS) \
		$(BUILD_DIR)/first_user_wrong_hart.o linker.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) \
		$(FIRST_USER_COMMON_OBJECTS) \
		$(BUILD_DIR)/first_user_wrong_hart.o -o $@
