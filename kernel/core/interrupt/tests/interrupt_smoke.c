#include "../interrupt_internal.h"
#include "interrupt_test_vector.h"
#include "../../arch/riscv/csr.h"
#include "../../sync/sync_internal.h"
#include "../../../include/base/types.h"

#ifndef MINIRV_INTERRUPT_TEST_HARTS
#define MINIRV_INTERRUPT_TEST_HARTS 4
#endif

#define MINIRV_INTERRUPT_TEST_TICKS 3ULL
#define MINIRV_QEMU_TEST_ADDRESS 0x00100000ULL
#define MINIRV_QEMU_TEST_PASS 0x00005555U
#define MINIRV_QEMU_TEST_FAIL 0x00013333U

static volatile u64 interrupt_test_start;
static volatile u64 interrupt_test_arrived;
static volatile u64 interrupt_test_failures;
static volatile u64 interrupt_test_plic_enabled;
static volatile u64 interrupt_test_plic_hart0_disabled;
static volatile u64 interrupt_test_handler_calls;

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

static void interrupt_test_source_handler(void)
{
  (void)atomic_add(&interrupt_test_handler_calls, 1);
}

static void record_failure(u64 failure_mask)
{
  u64 previous;

  __asm__ volatile(
      "amoor.d %0, %2, (%1)"
      : "=r"(previous)
      : "r"(&interrupt_test_failures), "r"(failure_mask)
      : "memory");

  (void)previous;
}

__attribute__((noreturn))
static void finish_test(i32 failed)
{
  volatile u32 *test_device =
      (volatile u32 *)(vaddr_t)MINIRV_QEMU_TEST_ADDRESS;

  (void)riscv_interrupt_disable();
  riscv_clear_sie(RISCV_SIE_SSIE | RISCV_SIE_SEIE);
  riscv_clear_sip(RISCV_SIP_SSIP);
  riscv_memory_fence();
  *test_device = failed ? MINIRV_QEMU_TEST_FAIL : MINIRV_QEMU_TEST_PASS;
  riscv_memory_fence();

  for (;;) {
    riscv_wait_for_interrupt();
  }
}

void interrupt_test_handle(void)
{
  u64 cause = riscv_read_scause();

  if (cause !=
      (RISCV_SCAUSE_INTERRUPT |
       RISCV_SCAUSE_SUPERVISOR_SOFTWARE)) {
    record_failure(1ULL << 0);
    return;
  }

  interrupt_handle_timer();
}

static void validate_plic(u32 hart_id)
{
  u32 source = MINIRV_PLIC_SOURCE_UART;

  if (interrupt_dispatch_source(
          MINIRV_PLIC_SOURCE_VIRTIO) != 0) {
    record_failure(1ULL << 12);
  }

  if (interrupt_dispatch_source(source) == 0) {
    record_failure(1ULL << 13);
  }

  if (interrupt_source_is_enabled(source) != 0) {
    record_failure(1ULL << 1);
  }

  interrupt_enable_source(source);
  if (interrupt_source_is_enabled(source) == 0) {
    record_failure(1ULL << 2);
  }

  riscv_memory_fence();
  (void)atomic_add(&interrupt_test_plic_enabled, 1);

  if (hart_id == 0) {
    while (interrupt_test_plic_enabled !=
           MINIRV_INTERRUPT_TEST_HARTS) {
      __asm__ volatile("nop");
    }

    interrupt_disable_source(source);
    if (interrupt_source_is_enabled(source) != 0) {
      record_failure(1ULL << 3);
    }

    riscv_memory_fence();
    interrupt_test_plic_hart0_disabled = 1;
  } else {
    while (interrupt_test_plic_hart0_disabled == 0) {
      __asm__ volatile("nop");
    }

    riscv_memory_fence();
    if (interrupt_source_is_enabled(source) == 0) {
      record_failure(1ULL << 11);
    }

    interrupt_disable_source(source);
  }

  if (interrupt_claim() != 0) {
    record_failure(1ULL << 4);
  }

  interrupt_enable_external();
  if ((riscv_read_sie() & RISCV_SIE_SEIE) == 0) {
    record_failure(1ULL << 5);
  }

  interrupt_disable_external();
  if ((riscv_read_sie() & RISCV_SIE_SEIE) != 0) {
    record_failure(1ULL << 6);
  }
}

__attribute__((noreturn))
void kernel_main(u64 hart_id, paddr_t device_tree_address)
{
  if (hart_id >= MINIRV_INTERRUPT_TEST_HARTS ||
      device_tree_address == 0) {
    finish_test(1);
  }

  sync_cpu_init();

  if (hart_id == 0) {
    interrupt_system_init();
    interrupt_register_source_handler(
        MINIRV_PLIC_SOURCE_UART,
        interrupt_test_source_handler);
#ifdef MINIRV_INTERRUPT_TEST_DUPLICATE_HANDLER
    interrupt_register_source_handler(
        MINIRV_PLIC_SOURCE_UART,
        interrupt_test_source_handler);
#endif
    riscv_memory_fence();
    interrupt_test_start = 1;
  } else {
    while (interrupt_test_start == 0) {
      __asm__ volatile("nop");
    }
    riscv_memory_fence();
  }

  interrupt_cpu_init();

#ifdef MINIRV_INTERRUPT_TEST_LATE_HANDLER
  if (hart_id == 0) {
    interrupt_register_source_handler(
        MINIRV_PLIC_SOURCE_VIRTIO,
        interrupt_test_source_handler);
  }
#endif

#ifdef MINIRV_INTERRUPT_TEST_INVALID_SOURCE
  if (hart_id == 0) {
    interrupt_enable_source(0);
  }

  for (;;) {
    riscv_wait_for_interrupt();
  }
#endif

  validate_plic((u32)hart_id);

  riscv_write_stvec((vaddr_t)interrupt_test_vector);
  interrupt_enable_timer();

  if ((riscv_read_sie() & RISCV_SIE_SSIE) == 0) {
    record_failure(1ULL << 7);
  }

  riscv_interrupt_enable();

  while (interrupt_timer_ticks((u32)hart_id) <
         MINIRV_INTERRUPT_TEST_TICKS) {
    riscv_wait_for_interrupt();
  }

  (void)riscv_interrupt_disable();
  interrupt_disable_timer();

  if ((riscv_read_sie() & RISCV_SIE_SSIE) != 0 ||
      (riscv_read_sip() & RISCV_SIP_SSIP) != 0) {
    record_failure(1ULL << 8);
  }

  riscv_memory_fence();
  (void)atomic_add(&interrupt_test_arrived, 1);

  if (hart_id == 0) {
    u32 checked_hart;

    while (interrupt_test_arrived !=
           MINIRV_INTERRUPT_TEST_HARTS) {
      __asm__ volatile("nop");
    }

    riscv_memory_fence();

    for (checked_hart = 0;
         checked_hart < MINIRV_INTERRUPT_TEST_HARTS;
         ++checked_hart) {
      if (interrupt_timer_ticks(checked_hart) <
          MINIRV_INTERRUPT_TEST_TICKS) {
        record_failure(1ULL << 9);
      }
    }

    if (interrupt_test_handler_calls !=
        MINIRV_INTERRUPT_TEST_HARTS) {
      record_failure(1ULL << 14);
    }

#ifdef MINIRV_INTERRUPT_TEST_FORCE_FAILURE
    record_failure(1ULL << 10);
#endif

    finish_test(interrupt_test_failures != 0);
  }

  for (;;) {
    riscv_wait_for_interrupt();
  }
}
