#include "include/boot_config.h"
#include "../kernel/core/arch/riscv/csr.h"
#include "../kernel/include/base/types.h"

volatile paddr_t boot_primary_device_tree;
volatile u8 boot_hart_online[MINIRV_BOOT_MAX_HARTS];

__attribute__((noreturn))
void kernel_main(u64 hart_id, paddr_t device_tree_address)
{
  if (hart_id < MINIRV_BOOT_MAX_HARTS) {
    boot_hart_online[hart_id] = 1;
  }

  if (hart_id == 0) {
    boot_primary_device_tree = device_tree_address;
  }

  riscv_memory_fence();

  for (;;) {
    riscv_wait_for_interrupt();
  }
}
