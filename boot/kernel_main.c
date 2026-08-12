#include "include/boot_config.h"
#include "../kernel/core/arch/riscv/csr.h"
#include "../kernel/core/interrupt/interrupt_internal.h"
#include "../kernel/core/process/exec_internal.h"
#include "../kernel/core/sync/sync_internal.h"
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
static void boot_fail_stop(void)
{
  (void)riscv_interrupt_disable();

  for (;;) {
    riscv_wait_for_interrupt();
  }
}

__attribute__((noreturn))
void kernel_main(u64 hart_id, paddr_t device_tree_address)
{
  sync_cpu_init();

  if (hart_id == 0) {
    boot_primary_device_tree = device_tree_address;
    uart_init_early();
    memory_system_init();
    vm_system_init();
    interrupt_system_init();
    process_system_init();
    scheduler_system_init();
    trap_system_init();
    syscall_system_init();
    if (process_syscalls_register() != MINIRV_OK) {
      boot_fail_stop();
    }
    trap_user_system_init();
    console_system_init();
    if (block_device_system_init() != MINIRV_OK ||
        buffer_cache_system_init() != MINIRV_OK ||
        filesystem_init_early() != MINIRV_OK ||
        file_syscalls_register() != MINIRV_OK) {
      boot_fail_stop();
    }
    process_create_first_user();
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

  if (hart_id < MINIRV_BOOT_MAX_HARTS) {
    boot_hart_online[hart_id] = 1;
  }

  riscv_memory_fence();
  scheduler_run();

  for (;;) {
    riscv_wait_for_interrupt();
  }
}
