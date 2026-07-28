#include "../sync_internal.h"
#include "../../arch/riscv/csr.h"
#include "../../../include/base/types.h"

#ifndef MINIRV_SYNC_TEST_HARTS
#define MINIRV_SYNC_TEST_HARTS 4
#endif

#define MINIRV_SYNC_TEST_ITERATIONS 4000ULL
#define MINIRV_QEMU_TEST_ADDRESS 0x00100000ULL
#define MINIRV_QEMU_TEST_PASS 0x00005555U
#define MINIRV_QEMU_TEST_FAIL 0x00013333U

static struct spinlock sync_test_lock;
static volatile u64 sync_test_start;
static volatile u64 sync_test_arrived;
static volatile u64 sync_test_failures;
static volatile u64 sync_test_counter;
static volatile u64 sync_test_inside;
static volatile u64 sync_test_attack;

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
      : "r"(&sync_test_failures), "r"(failure_mask)
      : "memory");

  (void)previous;
}

__attribute__((noreturn))
static void finish_test(i32 failed)
{
  volatile u32 *test_device =
      (volatile u32 *)(vaddr_t)MINIRV_QEMU_TEST_ADDRESS;

  (void)riscv_interrupt_disable();
  riscv_memory_fence();
  *test_device = failed ? MINIRV_QEMU_TEST_FAIL : MINIRV_QEMU_TEST_PASS;
  riscv_memory_fence();

  for (;;) {
    riscv_wait_for_interrupt();
  }
}

static void validate_interrupt_nesting(void)
{
  if (interrupt_is_enabled() != 0 ||
      interrupt_disable_depth() != 0 ||
      spinlock_held_count() != 0) {
    record_failure(1ULL << 0);
  }

  interrupt_push_disable();
  interrupt_push_disable();

  if (interrupt_is_enabled() != 0 ||
      interrupt_disable_depth() != 2) {
    record_failure(1ULL << 1);
  }

  interrupt_pop_restore();
  if (interrupt_is_enabled() != 0 ||
      interrupt_disable_depth() != 1) {
    record_failure(1ULL << 2);
  }

  interrupt_pop_restore();
  if (interrupt_is_enabled() != 0 ||
      interrupt_disable_depth() != 0) {
    record_failure(1ULL << 3);
  }

  riscv_interrupt_enable();
  interrupt_push_disable();

  if (interrupt_is_enabled() != 0 ||
      interrupt_disable_depth() != 1) {
    record_failure(1ULL << 4);
  }

  interrupt_pop_restore();
  if (interrupt_is_enabled() == 0 ||
      interrupt_disable_depth() != 0) {
    record_failure(1ULL << 5);
  }

  (void)riscv_interrupt_disable();
}

static void exercise_shared_lock(void)
{
  u64 iteration;

  for (iteration = 0;
       iteration < MINIRV_SYNC_TEST_ITERATIONS;
       ++iteration) {
    u64 value;
    u64 delay;

    spinlock_acquire(&sync_test_lock);

    if (spinlock_holding(&sync_test_lock) == 0 ||
        interrupt_is_enabled() != 0 ||
        interrupt_disable_depth() != 1 ||
        spinlock_held_count() != 1) {
      record_failure(1ULL << 6);
    }

    if (sync_test_inside != 0) {
      record_failure(1ULL << 7);
    }

    sync_test_inside = 1;
    value = sync_test_counter;

    for (delay = 0; delay < 8; ++delay) {
      __asm__ volatile("nop");
    }

    sync_test_counter = value + 1;
    sync_test_inside = 0;
    spinlock_release(&sync_test_lock);

    if (spinlock_holding(&sync_test_lock) != 0 ||
        interrupt_is_enabled() != 0 ||
        interrupt_disable_depth() != 0 ||
        spinlock_held_count() != 0) {
      record_failure(1ULL << 8);
    }
  }
}

__attribute__((noreturn))
void kernel_main(u64 hart_id, paddr_t device_tree_address)
{
  if (hart_id >= MINIRV_SYNC_TEST_HARTS ||
      device_tree_address == 0) {
    finish_test(1);
  }

  sync_cpu_init();

  if (hart_id == 0) {
    spinlock_init(&sync_test_lock, "sync-test");
    riscv_memory_fence();
    sync_test_start = 1;
  } else {
    while (sync_test_start == 0) {
      __asm__ volatile("nop");
    }
    riscv_memory_fence();
  }

#ifdef MINIRV_SYNC_TEST_DOUBLE_ACQUIRE
  if (hart_id == 0) {
    spinlock_acquire(&sync_test_lock);
    spinlock_acquire(&sync_test_lock);
  }

  for (;;) {
    riscv_wait_for_interrupt();
  }
#endif

#ifdef MINIRV_SYNC_TEST_WRONG_RELEASE
  if (hart_id == 0) {
    spinlock_acquire(&sync_test_lock);
    riscv_memory_fence();
    sync_test_attack = 1;

    for (;;) {
      riscv_wait_for_interrupt();
    }
  }

  if (hart_id == 1) {
    while (sync_test_attack == 0) {
      __asm__ volatile("nop");
    }
    riscv_memory_fence();
    spinlock_release(&sync_test_lock);
  }

  for (;;) {
    riscv_wait_for_interrupt();
  }
#endif

  validate_interrupt_nesting();
  exercise_shared_lock();

  riscv_memory_fence();
  (void)atomic_add(&sync_test_arrived, 1);

  if (hart_id == 0) {
    while (sync_test_arrived != MINIRV_SYNC_TEST_HARTS) {
      __asm__ volatile("nop");
    }

    riscv_memory_fence();

    if (sync_test_counter !=
            MINIRV_SYNC_TEST_HARTS *
                MINIRV_SYNC_TEST_ITERATIONS ||
        sync_test_inside != 0 ||
        spinlock_holding(&sync_test_lock) != 0) {
      record_failure(1ULL << 9);
    }

#ifdef MINIRV_SYNC_TEST_FORCE_FAILURE
    record_failure(1ULL << 10);
#endif

    finish_test(sync_test_failures != 0);
  }

  for (;;) {
    riscv_wait_for_interrupt();
  }
}
