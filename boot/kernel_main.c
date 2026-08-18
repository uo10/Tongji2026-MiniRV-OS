#include "include/boot_config.h"
#include "include/observability.h"
#include "../kernel/core/arch/riscv/csr.h"
#include "../kernel/core/interrupt/interrupt_internal.h"
#include "../kernel/core/klog/klog_internal.h"
#include "../kernel/core/process/exec_internal.h"
#include "../kernel/core/scheduler/scheduler_internal.h"
#include "../kernel/core/sync/sync_internal.h"
#include "../kernel/core/syscall/syscall_internal.h"
#include "../kernel/core/trap/user_trap_internal.h"
#include "../kernel/core/vm/vm_internal.h"
#include "../kernel/include/api/core/process.h"
#include "../kernel/include/api/core/scheduler.h"
#include "../kernel/include/api/core/syscall.h"
#include "../kernel/include/api/core/trap.h"
#include "../kernel/include/api/core/memory.h"
#include "../kernel/include/api/io/console.h"
#include "../kernel/include/api/io/file_syscalls.h"
#include "../kernel/include/api/io/storage.h"
#include "../kernel/include/base/error.h"
#include "../kernel/include/base/types.h"

volatile paddr_t boot_primary_device_tree;
volatile u8 boot_hart_online[MINIRV_BOOT_MAX_HARTS];
static volatile u32 boot_address_space_ready;

__attribute__((noreturn))
void kernel_main(u64 hart_id, paddr_t device_tree_address)
{
  sync_cpu_init();

  if (hart_id == 0) {
    boot_primary_device_tree = device_tree_address;
    uart_init_early();
    klog_system_init(KLOG_LEVEL_INFO);
    boot_observability_system_init();
    boot_observability_emit_stage("boot");
    klog_log(
        KLOG_LEVEL_INFO,
        "MiniRV-OS boot hart=%llu dtb=%p",
        (unsigned long long)hart_id,
        (void *)(vaddr_t)device_tree_address);
    memory_system_init();
    boot_observability_emit_stage("memory");
    vm_system_init();
    boot_observability_emit_stage("vm");
    interrupt_system_init();
    interrupt_register_source_handler(
        MINIRV_PLIC_SOURCE_UART,
        uart_handle_interrupt);
    process_system_init();
    boot_observability_emit_stage("process");
    scheduler_system_init();
    trap_system_init();
    syscall_system_init();
    syscall_register_observer(
        boot_observability_emit_syscall);
    if (process_syscalls_register() != MINIRV_OK) {
      panic("process syscall registration failed");
    }
    trap_user_system_init();
    boot_observability_emit_stage("interrupt_trap");
    klog_log(KLOG_LEVEL_INFO,
             "A core services initialized");
    console_system_init();
    if (block_device_system_init() != MINIRV_OK) {
      panic("block device initialization failed");
    }
    if (buffer_cache_system_init() != MINIRV_OK) {
      panic("buffer cache initialization failed");
    }
    if (filesystem_init_early() != MINIRV_OK) {
      panic("early filesystem initialization failed");
    }
    boot_observability_emit_stage("filesystem");
    if (file_syscalls_register() != MINIRV_OK) {
      panic("file syscall registration failed");
    }
    klog_log(KLOG_LEVEL_INFO,
             "B I/O services initialized");
    process_create_first_user();
    boot_observability_emit_stage("first_user");
    klog_log(KLOG_LEVEL_INFO,
             "first user process published");
    riscv_memory_fence();
    boot_address_space_ready = 1;
  } else {
    while (boot_address_space_ready == 0) {
      __asm__ volatile("nop");
    }
    riscv_memory_fence();
  }

  vm_cpu_init();
  interrupt_cpu_init();
  trap_cpu_init();
  if (hart_id == 0) {
    interrupt_enable_source(MINIRV_PLIC_SOURCE_UART);
    interrupt_enable_external();
  }

  if (hart_id < MINIRV_BOOT_MAX_HARTS) {
    boot_hart_online[hart_id] = 1;
  }

  riscv_memory_fence();
  if (hart_id == 0) {
    scheduler_register_idle_observer(
        boot_observability_poll_system);
  }
  scheduler_run();

  for (;;) {
    riscv_wait_for_interrupt();
  }
}
