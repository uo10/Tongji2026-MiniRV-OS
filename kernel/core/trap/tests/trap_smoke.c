#include "../trap_internal.h"
#include "trap_register_probe.h"
#include "../../../include/api/core/trap.h"
#include "../../arch/riscv/csr.h"
#include "../../interrupt/interrupt_internal.h"
#include "../../sync/sync_internal.h"

#ifndef MINIRV_TRAP_TEST_HARTS
#define MINIRV_TRAP_TEST_HARTS 4
#endif

#define MINIRV_TRAP_TEST_MINIMUM_TICKS 3ULL
#define MINIRV_QEMU_TEST_ADDRESS 0x00100000ULL
#define MINIRV_QEMU_TEST_PASS 0x00005555U
#define MINIRV_QEMU_TEST_FAIL 0x00013333U

static const u64 expected_registers[
    MINIRV_TRAP_PROBE_REGISTER_COUNT] = {
  0x101, 0x102, 0x103, 0x104, 0x105,
  0x106, 0x107, 0x201, 0x202, 0x203,
  0x204, 0x205, 0x206, 0x207, 0x208
};

static u64 captured_registers[
    MINIRV_TRAP_TEST_HARTS][MINIRV_TRAP_PROBE_REGISTER_COUNT];
static volatile u64 trap_test_start;
static volatile u64 trap_test_arrived;
static volatile u64 trap_test_failures;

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
      : "r"(&trap_test_failures), "r"(failure_mask)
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

static void validate_registers(u32 hart_id)
{
  u32 index;

  for (index = 0;
       index < MINIRV_TRAP_PROBE_REGISTER_COUNT;
       ++index) {
    if (captured_registers[hart_id][index] !=
        expected_registers[index]) {
      record_failure(1ULL << 0);
      return;
    }
  }
}

static void validate_last_trap(u32 hart_id)
{
  const struct trap_record *record = trap_last_record(hart_id);

  if (record->cause !=
          (RISCV_SCAUSE_INTERRUPT |
           RISCV_SCAUSE_SUPERVISOR_SOFTWARE) ||
      (record->status & RISCV_SSTATUS_SPP) == 0 ||
      record->exception_pc == 0) {
    record_failure(1ULL << 1);
  }
}

__attribute__((noreturn))
void kernel_main(u64 hart_id, paddr_t device_tree_address)
{
  if (hart_id >= MINIRV_TRAP_TEST_HARTS ||
      device_tree_address == 0) {
    finish_test(1);
  }

  sync_cpu_init();

  if (hart_id == 0) {
    interrupt_system_init();
    trap_system_init();
    riscv_memory_fence();
    trap_test_start = 1;
  } else {
    while (trap_test_start == 0) {
      __asm__ volatile("nop");
    }
    riscv_memory_fence();
  }

  interrupt_cpu_init();
  trap_cpu_init();

#ifdef MINIRV_TRAP_TEST_ILLEGAL_INSTRUCTION
  if (hart_id == 0) {
    __asm__ volatile(".word 0");
  }

  for (;;) {
    riscv_wait_for_interrupt();
  }
#endif

  trap_register_probe(captured_registers[hart_id]);
  (void)riscv_interrupt_disable();
  interrupt_disable_timer();

  validate_registers((u32)hart_id);
  validate_last_trap((u32)hart_id);

  if (interrupt_timer_ticks((u32)hart_id) <
      MINIRV_TRAP_TEST_MINIMUM_TICKS) {
    record_failure(1ULL << 2);
  }

  riscv_memory_fence();
  (void)atomic_add(&trap_test_arrived, 1);

  if (hart_id == 0) {
    while (trap_test_arrived != MINIRV_TRAP_TEST_HARTS) {
      __asm__ volatile("nop");
    }

#ifdef MINIRV_TRAP_TEST_FORCE_FAILURE
    record_failure(1ULL << 3);
#endif

    finish_test(trap_test_failures != 0);
  }

  for (;;) {
    riscv_wait_for_interrupt();
  }
}
