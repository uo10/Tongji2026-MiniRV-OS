#include "../sync_internal.h"
#include "../../process/process_internal.h"
#include "../../scheduler/scheduler_internal.h"
#include "../../vm/vm_internal.h"
#include "../../../include/api/core/memory.h"
#include "../../../include/api/core/process.h"
#include "../../../include/api/core/scheduler.h"
#include "../../../include/api/core/sync.h"
#include "../../arch/riscv/csr.h"

#ifndef MINIRV_SLEEPLOCK_TEST_HARTS
#define MINIRV_SLEEPLOCK_TEST_HARTS 4
#endif

#define MINIRV_SLEEPLOCK_TEST_PROCESSES 4U
#define MINIRV_SLEEPLOCK_TEST_CONTENDERS 3U
#define MINIRV_QEMU_TEST_ADDRESS 0x00100000ULL
#define MINIRV_QEMU_TEST_PASS 0x00005555U
#define MINIRV_QEMU_TEST_FAIL_SIGNATURE 0x00003333U

#if defined(MINIRV_SLEEPLOCK_TEST_UNINITIALIZED) || \
    defined(MINIRV_SLEEPLOCK_TEST_NO_PROCESS) || \
    defined(MINIRV_SLEEPLOCK_TEST_RECURSIVE) || \
    defined(MINIRV_SLEEPLOCK_TEST_UNLOCKED_RELEASE) || \
    defined(MINIRV_SLEEPLOCK_TEST_WRONG_OWNER) || \
    defined(MINIRV_SLEEPLOCK_TEST_WITH_SPINLOCK)
#define MINIRV_SLEEPLOCK_FAIL_STOP_CASE
#endif

static volatile u64 sleeplock_test_ready;
static struct sleeplock sleeplock_test_lock;
static struct spinlock sleeplock_test_spinlock;

#ifndef MINIRV_SLEEPLOCK_FAIL_STOP_CASE
static volatile u64 sleeplock_test_quiescent_harts;
static volatile u64 sleeplock_test_failures;
static volatile u64 sleeplock_test_holder_ready;
static volatile u64 sleeplock_test_observed_sleepers;
static volatile u64 sleeplock_test_completed;
static volatile u64 sleeplock_test_inside;
static volatile u64 sleeplock_test_counter;
static u64 sleeplock_test_initial_free_pages;
static struct process *
    sleeplock_test_processes[
        MINIRV_SLEEPLOCK_TEST_PROCESSES];
#endif

#ifdef MINIRV_SLEEPLOCK_TEST_WRONG_OWNER
static volatile u64 sleeplock_test_wrong_owner_ready;
#endif

#ifndef MINIRV_SLEEPLOCK_FAIL_STOP_CASE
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
      : "r"(&sleeplock_test_failures),
        "r"(failure_mask)
      : "memory");

  (void)previous;
}
#endif

__attribute__((noreturn))
static void wait_forever(void)
{
  (void)riscv_interrupt_disable();

  for (;;) {
    riscv_wait_for_interrupt();
  }
}

__attribute__((noreturn))
static void finish_test(i32 result_code)
{
  volatile u32 *test_device =
      (volatile u32 *)(vaddr_t)MINIRV_QEMU_TEST_ADDRESS;
  u32 result = MINIRV_QEMU_TEST_PASS;

  if (result_code > 0) {
    result =
        ((u32)result_code << 16) |
        MINIRV_QEMU_TEST_FAIL_SIGNATURE;
  }

  vm_cpu_disable();
  riscv_memory_fence();
  *test_device = result;
  riscv_memory_fence();

  for (;;) {
    riscv_wait_for_interrupt();
  }
}

#ifndef MINIRV_SLEEPLOCK_TEST_NO_PROCESS
static struct process *create_scheduled_process(
    scheduler_process_entry_t entry,
    void *argument)
{
  struct process *process =
      process_allocate((struct process *)0);

  if (process == (struct process *)0) {
    return (struct process *)0;
  }

  scheduler_prepare_process(process, entry, argument);
  process_make_runnable(process);
  return process;
}
#endif

#ifdef MINIRV_SLEEPLOCK_FAIL_STOP_CASE
#if !defined(MINIRV_SLEEPLOCK_TEST_NO_PROCESS) && \
    !defined(MINIRV_SLEEPLOCK_TEST_WRONG_OWNER)
static void sleeplock_failure_entry(void *argument)
{
  (void)argument;
  (void)&sleeplock_test_lock;
  (void)&sleeplock_test_spinlock;

#if defined(MINIRV_SLEEPLOCK_TEST_UNINITIALIZED)
  sleeplock_acquire(&sleeplock_test_lock);
#elif defined(MINIRV_SLEEPLOCK_TEST_RECURSIVE)
  sleeplock_acquire(&sleeplock_test_lock);
  sleeplock_acquire(&sleeplock_test_lock);
#elif defined(MINIRV_SLEEPLOCK_TEST_UNLOCKED_RELEASE)
  sleeplock_release(&sleeplock_test_lock);
#elif defined(MINIRV_SLEEPLOCK_TEST_WITH_SPINLOCK)
  spinlock_acquire(&sleeplock_test_spinlock);
  sleeplock_acquire(&sleeplock_test_lock);
#endif

  finish_test(1);
}
#endif

#ifdef MINIRV_SLEEPLOCK_TEST_WRONG_OWNER
static void sleeplock_wrong_owner_holder(void *argument)
{
  (void)argument;
  sleeplock_acquire(&sleeplock_test_lock);
  sleeplock_test_wrong_owner_ready = 1;
  riscv_memory_fence();

  for (;;) {
    scheduler_yield();
  }
}

static void sleeplock_wrong_owner_attacker(void *argument)
{
  (void)argument;

  while (sleeplock_test_wrong_owner_ready == 0) {
    scheduler_yield();
  }
  riscv_memory_fence();
  sleeplock_release(&sleeplock_test_lock);
  finish_test(1);
}
#endif
#else
static void sleeplock_holder_entry(void *argument)
{
  (void)argument;
  sleeplock_acquire(&sleeplock_test_lock);

  if (spinlock_held_count() != 0 ||
      interrupt_disable_depth() != 0) {
    record_failure(1ULL << 0);
  }
  if (sleeplock_test_inside != 0) {
    record_failure(1ULL << 1);
  }

  sleeplock_test_inside = 1;
  ++sleeplock_test_counter;
  sleeplock_test_holder_ready = 1;
  riscv_memory_fence();

  while (process_count_state(PROCESS_SLEEPING) <
         MINIRV_SLEEPLOCK_TEST_CONTENDERS) {
    scheduler_yield();
    if (sleeplock_test_inside != 1) {
      record_failure(1ULL << 2);
    }
  }

  sleeplock_test_observed_sleepers =
      process_count_state(PROCESS_SLEEPING);
  sleeplock_test_inside = 0;
  sleeplock_release(&sleeplock_test_lock);
  (void)atomic_add(&sleeplock_test_completed, 1);
  process_exit(0x401);
}

static void sleeplock_contender_entry(void *argument)
{
  u64 contender_id = (u64)(vaddr_t)argument;

  while (sleeplock_test_holder_ready == 0) {
    scheduler_yield();
  }
  riscv_memory_fence();

  sleeplock_acquire(&sleeplock_test_lock);
  if (spinlock_held_count() != 0 ||
      interrupt_disable_depth() != 0 ||
      sleeplock_test_inside != 0) {
    record_failure(1ULL << 3);
  }

  sleeplock_test_inside = contender_id + 2;
  ++sleeplock_test_counter;
  scheduler_yield();
  if (sleeplock_test_inside != contender_id + 2) {
    record_failure(1ULL << 4);
  }

  sleeplock_test_inside = 0;
  sleeplock_release(&sleeplock_test_lock);
  (void)atomic_add(&sleeplock_test_completed, 1);
  process_exit((i32)(0x410 + contender_id));
}

static void create_positive_processes(void)
{
  u32 index;

  sleeplock_test_processes[0] =
      create_scheduled_process(
          sleeplock_holder_entry,
          (void *)0);
  if (sleeplock_test_processes[0] ==
      (struct process *)0) {
    finish_test(1);
  }

  for (index = 1;
       index < MINIRV_SLEEPLOCK_TEST_PROCESSES;
       ++index) {
    sleeplock_test_processes[index] =
        create_scheduled_process(
            sleeplock_contender_entry,
            (void *)(vaddr_t)(index - 1U));
    if (sleeplock_test_processes[index] ==
        (struct process *)0) {
      finish_test(1);
    }
  }
}

static i32 first_failure_code(u64 failures)
{
  i32 code = 1;

  while ((failures & 1ULL) == 0) {
    failures >>= 1;
    ++code;
  }

  return code;
}

static void validate_and_reap(void)
{
  u32 index;

  if (sleeplock_test_observed_sleepers !=
          MINIRV_SLEEPLOCK_TEST_CONTENDERS ||
      sleeplock_test_completed !=
          MINIRV_SLEEPLOCK_TEST_PROCESSES ||
      sleeplock_test_counter !=
          MINIRV_SLEEPLOCK_TEST_PROCESSES ||
      sleeplock_test_inside != 0) {
    record_failure(1ULL << 5);
  }

  if (sleeplock_test_processes[0]->exit_status !=
      0x401) {
    record_failure(1ULL << 6);
  }
  for (index = 1;
       index < MINIRV_SLEEPLOCK_TEST_PROCESSES;
       ++index) {
    if (sleeplock_test_processes[index]->exit_status !=
        (i32)(0x40f + index)) {
      record_failure(1ULL << 6);
    }
  }

  for (index = 0;
       index < MINIRV_SLEEPLOCK_TEST_PROCESSES;
       ++index) {
    process_reap(sleeplock_test_processes[index]);
  }

  if (process_count_state(PROCESS_UNUSED) !=
          MINIRV_PROCESS_TABLE_CAPACITY ||
      memory_free_pages() !=
          sleeplock_test_initial_free_pages) {
    record_failure(1ULL << 7);
  }

#ifdef MINIRV_SLEEPLOCK_TEST_FORCE_FAILURE
  record_failure(1ULL << 8);
#endif
}
#endif

__attribute__((noreturn))
void kernel_main(u64 hart_id, paddr_t device_tree_address)
{
  if (hart_id >= MINIRV_SLEEPLOCK_TEST_HARTS ||
      device_tree_address == 0) {
    wait_forever();
  }

  sync_cpu_init();

  if (hart_id == 0) {
    memory_system_init();
    vm_system_init();
    process_system_init();
    scheduler_system_init();
    spinlock_init(
        &sleeplock_test_spinlock,
        "sleeplock-test-spin");

#if !defined(MINIRV_SLEEPLOCK_TEST_UNINITIALIZED)
    sleeplock_init(
        &sleeplock_test_lock,
        "sleeplock-test");
#endif

#if defined(MINIRV_SLEEPLOCK_TEST_NO_PROCESS)
    /* No process is created for this fail-stop case. */
#elif defined(MINIRV_SLEEPLOCK_TEST_WRONG_OWNER)
    if (create_scheduled_process(
            sleeplock_wrong_owner_holder,
            (void *)0) == (struct process *)0 ||
        create_scheduled_process(
            sleeplock_wrong_owner_attacker,
            (void *)0) == (struct process *)0) {
      finish_test(1);
    }
#elif defined(MINIRV_SLEEPLOCK_FAIL_STOP_CASE)
    if (create_scheduled_process(
            sleeplock_failure_entry,
            (void *)0) == (struct process *)0) {
      finish_test(1);
    }
#else
    sleeplock_test_initial_free_pages =
        memory_free_pages();
    create_positive_processes();
#endif

    riscv_memory_fence();
    sleeplock_test_ready = 1;
  } else {
    while (sleeplock_test_ready == 0) {
      __asm__ volatile("nop");
    }
    riscv_memory_fence();
  }

  vm_cpu_init();
  riscv_interrupt_enable();

#if defined(MINIRV_SLEEPLOCK_TEST_NO_PROCESS)
  if (hart_id == 0) {
    sleeplock_acquire(&sleeplock_test_lock);
    finish_test(1);
  }
  wait_forever();
#elif defined(MINIRV_SLEEPLOCK_FAIL_STOP_CASE)
  for (;;) {
    (void)scheduler_run_once();
  }
#else
  while (process_count_state(PROCESS_ZOMBIE) !=
         MINIRV_SLEEPLOCK_TEST_PROCESSES) {
    (void)scheduler_run_once();
  }

  riscv_memory_fence();
  (void)atomic_add(
      &sleeplock_test_quiescent_harts,
      1);

  if (hart_id == 0) {
    while (sleeplock_test_quiescent_harts !=
           MINIRV_SLEEPLOCK_TEST_HARTS) {
      __asm__ volatile("nop");
    }
    riscv_memory_fence();

    validate_and_reap();
    finish_test(
        sleeplock_test_failures == 0
            ? 0
            : first_failure_code(
                  sleeplock_test_failures));
  }

  wait_forever();
#endif
}
