#include "../include/boot_config.h"
#include "../include/linker_symbols.h"
#include "../../kernel/core/arch/riscv/csr.h"
#include "../../kernel/include/base/types.h"

#ifndef MINIRV_BOOT_TEST_HARTS
#define MINIRV_BOOT_TEST_HARTS 4
#endif

#define MINIRV_QEMU_TEST_ADDRESS 0x00100000ULL
#define MINIRV_QEMU_TEST_PASS 0x00005555U
#define MINIRV_QEMU_TEST_FAIL 0x00013333U

volatile u64 boot_test_bss_sentinel;
static volatile u64 boot_test_arrived;
static volatile u64 boot_test_failures;
static volatile u64 boot_test_stack_pointer[MINIRV_BOOT_TEST_HARTS];

static u64 atomic_add(volatile u64 *address, u64 value)
{
  u64 previous;

  __asm__ volatile(
      "amoadd.d %0, %2, (%1)"
      : "=r"(previous)
      : "r"(address), "r"(value)
      : "memory");

  return previous;
}

static void record_failure(u64 failure_mask)
{
  u64 previous;

  __asm__ volatile(
      "amoor.d %0, %2, (%1)"
      : "=r"(previous)
      : "r"(&boot_test_failures), "r"(failure_mask)
      : "memory");

  (void)previous;
}

__attribute__((noreturn))
static void finish_test(i32 failed)
{
  volatile u32 *test_device =
      (volatile u32 *)(vaddr_t)MINIRV_QEMU_TEST_ADDRESS;

  riscv_memory_fence();
  *test_device = failed ? MINIRV_QEMU_TEST_FAIL : MINIRV_QEMU_TEST_PASS;
  riscv_memory_fence();

  for (;;) {
    riscv_wait_for_interrupt();
  }
}

__attribute__((noreturn))
void kernel_main(u64 hart_id, paddr_t device_tree_address)
{
  u64 stack_pointer;

  __asm__ volatile("mv %0, sp" : "=r"(stack_pointer));

  if (hart_id >= MINIRV_BOOT_TEST_HARTS) {
    finish_test(1);
  }

  if (boot_test_bss_sentinel != 0) {
    record_failure(1ULL << 0);
  }

  if (device_tree_address == 0) {
    record_failure(1ULL << 1);
  }

  if ((riscv_read_sstatus() & RISCV_SSTATUS_SIE) != 0) {
    record_failure(1ULL << 2);
  }

  if (riscv_read_sie() != 0) {
    record_failure(1ULL << 3);
  }

  if (riscv_read_satp() != 0) {
    record_failure(1ULL << 4);
  }

  boot_test_stack_pointer[hart_id] = stack_pointer;

#ifdef MINIRV_BOOT_TEST_FORCE_FAILURE
  if (hart_id == 0) {
    record_failure(1ULL << 5);
  }
#endif

  riscv_memory_fence();
  (void)atomic_add(&boot_test_arrived, 1);

  if (hart_id == 0) {
    u64 index;

    while (boot_test_arrived != MINIRV_BOOT_TEST_HARTS) {
      __asm__ volatile("nop");
    }

    riscv_memory_fence();

    for (index = 0; index < MINIRV_BOOT_TEST_HARTS; ++index) {
      u64 stack_low =
          (u64)(vaddr_t)__boot_stack_bottom +
          index * MINIRV_BOOT_STACK_SIZE;
      u64 stack_high = stack_low + MINIRV_BOOT_STACK_SIZE;
      u64 observed = boot_test_stack_pointer[index];

      if (observed <= stack_low || observed > stack_high ||
          (observed & 0x0fULL) != 0) {
        record_failure(1ULL << 6);
      }
    }

    finish_test(boot_test_failures != 0);
  }

  for (;;) {
    riscv_wait_for_interrupt();
  }
}
