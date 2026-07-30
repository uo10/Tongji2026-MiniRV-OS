#include "scheduler_test.h"
#include "../scheduler_internal.h"
#include "../../../include/api/core/memory.h"
#include "../../../include/api/core/process.h"
#include "../../../include/api/core/scheduler.h"
#include "../../../include/base/constants.h"
#include "../../arch/riscv/csr.h"
#include "../../process/process_internal.h"
#include "../../sync/sync_internal.h"
#include "../../vm/vm_internal.h"

#ifndef MINIRV_SCHEDULER_TEST_HARTS
#define MINIRV_SCHEDULER_TEST_HARTS 4
#endif

#define MINIRV_SCHEDULER_TEST_TASKS 8U
#define MINIRV_SCHEDULER_TEST_ROUNDS 12U
#define MINIRV_QEMU_TEST_ADDRESS 0x00100000ULL
#define MINIRV_QEMU_TEST_PASS 0x00005555U
#define MINIRV_QEMU_TEST_FAIL 0x00013333U

struct scheduler_task_record {
  struct process *process;
  volatile u64 active;
  volatile u64 run_count;
  volatile u64 hart_mask;
  u32 index;
};

static volatile u64 scheduler_test_ready;
static volatile u64 scheduler_test_migration_stage;
static volatile u64 scheduler_test_migration_allow_hart_one;
static volatile u64 scheduler_test_migration_done;
static volatile u64 scheduler_test_migration_hart_mask;
static volatile u64 scheduler_test_work_start;
static volatile u64 scheduler_test_first_dispatches;
static volatile u64 scheduler_test_continue;
static volatile u64 scheduler_test_workers_finished;
static volatile u64 scheduler_test_quiescent_harts;
static volatile u64 scheduler_test_failures;
static u64 scheduler_test_initial_free_pages;
static struct process *scheduler_test_migration_process;
static struct spinlock scheduler_test_negative_lock;
static struct scheduler_task_record
    scheduler_test_tasks[MINIRV_SCHEDULER_TEST_TASKS];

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

static u64 atomic_or(volatile u64 *address, u64 value)
{
  u64 previous;

  __asm__ volatile(
      "amoor.d %0, %2, (%1)"
      : "=r"(previous)
      : "r"(address), "r"(value)
      : "memory");

  return previous;
}

static u64 atomic_swap(volatile u64 *address, u64 value)
{
  u64 previous;

  __asm__ volatile(
      "amoswap.d.aqrl %0, %2, (%1)"
      : "=r"(previous)
      : "r"(address), "r"(value)
      : "memory");

  return previous;
}

static void record_failure(u64 failure_mask)
{
  (void)atomic_or(&scheduler_test_failures,
                  failure_mask);
}

__attribute__((noreturn))
static void wait_forever(void)
{
  (void)riscv_interrupt_disable();

  for (;;) {
    riscv_wait_for_interrupt();
  }
}

__attribute__((noreturn))
static void finish_test(i32 failed)
{
  volatile u32 *test_device =
      (volatile u32 *)(vaddr_t)MINIRV_QEMU_TEST_ADDRESS;

  vm_cpu_disable();
  riscv_memory_fence();
  *test_device = failed ? MINIRV_QEMU_TEST_FAIL
                        : MINIRV_QEMU_TEST_PASS;
  riscv_memory_fence();

  for (;;) {
    riscv_wait_for_interrupt();
  }
}

static void wait_for_counter(volatile u64 *counter,
                             u64 expected)
{
  while (*counter != expected) {
    __asm__ volatile("nop");
  }

  riscv_memory_fence();
}

static void migration_entry(void *argument)
{
  u32 hart_id = (u32)riscv_read_hart_id();

  (void)argument;
  (void)atomic_or(
      &scheduler_test_migration_hart_mask,
      1ULL << hart_id);

  if (hart_id != 0 ||
      scheduler_test_migration_stage != 0) {
    record_failure(1ULL << 0);
  }

  scheduler_test_migration_stage = 1;
  riscv_memory_fence();

  (void)riscv_interrupt_disable();
  if (scheduler_test_context_probe() != 0) {
    record_failure(1ULL << 1);
  }

  hart_id = (u32)riscv_read_hart_id();
  (void)atomic_or(
      &scheduler_test_migration_hart_mask,
      1ULL << hart_id);
  if (hart_id != 1 ||
      scheduler_test_migration_stage != 1 ||
      interrupt_is_enabled() == 0) {
    record_failure(1ULL << 2);
  }

  scheduler_test_migration_stage = 2;
  riscv_memory_fence();
  scheduler_finish_current(0x51);
}

static void worker_entry(void *argument)
{
  struct scheduler_task_record *record =
      (struct scheduler_task_record *)argument;
  u32 round;

  if (record == (struct scheduler_task_record *)0) {
    record_failure(1ULL << 3);
    scheduler_finish_current(-1);
  }

  for (round = 0;
       round < MINIRV_SCHEDULER_TEST_ROUNDS;
       ++round) {
    u32 hart_id = (u32)riscv_read_hart_id();
    volatile u32 delay;

    if (atomic_swap(&record->active, 1) != 0) {
      record_failure(1ULL << 4);
    }

    if (process_current() != record->process ||
        process_current_id() != record->process->id ||
        interrupt_is_enabled() == 0) {
      record_failure(1ULL << 5);
    }

    (void)atomic_or(&record->hart_mask,
                    1ULL << hart_id);
    (void)atomic_add(&record->run_count, 1);

    for (delay = 0; delay < 64U; ++delay) {
      __asm__ volatile("nop");
    }

    if (atomic_swap(&record->active, 0) != 1) {
      record_failure(1ULL << 6);
    }

    scheduler_yield();
  }

  (void)atomic_add(&scheduler_test_workers_finished,
                   1);
  scheduler_finish_current(
      (i32)(0x100U + record->index));
}

#ifdef MINIRV_SCHEDULER_TEST_RETURNED_ENTRY
static void returning_entry(void *argument)
{
  (void)argument;
}
#endif

#ifdef MINIRV_SCHEDULER_TEST_LOCKED_YIELD
static void locked_yield_entry(void *argument)
{
  (void)argument;
  spinlock_acquire(&scheduler_test_negative_lock);
  scheduler_yield();
  spinlock_release(&scheduler_test_negative_lock);
}
#endif

static struct process *create_task(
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

static void run_fail_stop_case(u32 hart_id)
{
#if defined(MINIRV_SCHEDULER_TEST_UNINITIALIZED)
  if (hart_id == 0) {
    (void)scheduler_run_once();
    finish_test(1);
  }
  wait_forever();
#elif defined(MINIRV_SCHEDULER_TEST_UNPREPARED)
  if (hart_id == 0) {
    struct process *process =
        process_allocate((struct process *)0);

    if (process == (struct process *)0) {
      finish_test(1);
    }

    process_make_runnable(process);
    (void)scheduler_run_once();
    finish_test(1);
  }
  wait_forever();
#elif defined(MINIRV_SCHEDULER_TEST_NO_CURRENT)
  if (hart_id == 0) {
    scheduler_yield();
    finish_test(1);
  }
  wait_forever();
#elif defined(MINIRV_SCHEDULER_TEST_LOCKED_YIELD)
  if (hart_id == 0) {
    if (create_task(locked_yield_entry,
                    (void *)0) ==
        (struct process *)0) {
      finish_test(1);
    }

    (void)scheduler_run_once();
    finish_test(1);
  }
  wait_forever();
#elif defined(MINIRV_SCHEDULER_TEST_RETURNED_ENTRY)
  if (hart_id == 0) {
    if (create_task(returning_entry,
                    (void *)0) ==
        (struct process *)0) {
      finish_test(1);
    }

    (void)scheduler_run_once();
    finish_test(1);
  }
  wait_forever();
#else
  (void)hart_id;
#endif
}

static void create_worker_tasks(void)
{
  u32 index;

  for (index = 0;
       index < MINIRV_SCHEDULER_TEST_TASKS;
       ++index) {
    struct scheduler_task_record *record =
        &scheduler_test_tasks[index];

    record->process = (struct process *)0;
    record->active = 0;
    record->run_count = 0;
    record->hart_mask = 0;
    record->index = index;
    record->process = create_task(worker_entry,
                                  record);
    if (record->process == (struct process *)0) {
      record_failure(1ULL << 7);
      return;
    }
  }
}

static void validate_workers(void)
{
  u64 total_switches = 0;
  u64 expected_switches =
      2ULL +
      (u64)MINIRV_SCHEDULER_TEST_TASKS *
      ((u64)MINIRV_SCHEDULER_TEST_ROUNDS + 1ULL);
  u32 hart_id;
  u32 index;

  if (scheduler_test_migration_stage != 2 ||
      scheduler_test_migration_hart_mask !=
          ((1ULL << 0) | (1ULL << 1))) {
    record_failure(1ULL << 8);
  }

  for (hart_id = 0;
       hart_id < MINIRV_SCHEDULER_TEST_HARTS;
       ++hart_id) {
    u64 switches = scheduler_switch_count(hart_id);

    if (switches == 0) {
      record_failure(1ULL << 9);
    }
    total_switches += switches;
  }

  if (total_switches != expected_switches) {
    record_failure(1ULL << 10);
  }

  for (index = 0;
       index < MINIRV_SCHEDULER_TEST_TASKS;
       ++index) {
    struct scheduler_task_record *record =
        &scheduler_test_tasks[index];

    if (record->active != 0 ||
        record->run_count !=
            MINIRV_SCHEDULER_TEST_ROUNDS ||
        record->hart_mask == 0 ||
        process_state_read(record->process) !=
            PROCESS_ZOMBIE ||
        record->process->exit_status !=
            (i32)(0x100U + index)) {
      record_failure(1ULL << 11);
    }
  }
}

static void reap_workers(void)
{
  u32 index;

  for (index = 0;
       index < MINIRV_SCHEDULER_TEST_TASKS;
       ++index) {
    process_reap(scheduler_test_tasks[index].process);
    scheduler_test_tasks[index].process =
        (struct process *)0;
  }
}

__attribute__((noreturn))
void kernel_main(u64 hart_id, paddr_t device_tree_address)
{
  if (hart_id >= MINIRV_SCHEDULER_TEST_HARTS ||
      device_tree_address == 0) {
    wait_forever();
  }

  sync_cpu_init();

  if (hart_id == 0) {
    memory_system_init();
    vm_system_init();
    process_system_init();
#ifndef MINIRV_SCHEDULER_TEST_UNINITIALIZED
    scheduler_system_init();
#endif
    spinlock_init(&scheduler_test_negative_lock,
                  "scheduler-test");
    scheduler_test_initial_free_pages =
        memory_free_pages();
    riscv_memory_fence();
    scheduler_test_ready = 1;
  } else {
    while (scheduler_test_ready == 0) {
      __asm__ volatile("nop");
    }
    riscv_memory_fence();
  }

  vm_cpu_init();
  riscv_interrupt_enable();
  run_fail_stop_case((u32)hart_id);

  if (hart_id == 0) {
    scheduler_test_migration_process =
        create_task(migration_entry, (void *)0);
    if (scheduler_test_migration_process ==
        (struct process *)0) {
      finish_test(1);
    }

    if (scheduler_run_once() != 1 ||
        scheduler_test_migration_stage != 1 ||
        interrupt_is_enabled() == 0 ||
        process_state_read(
            scheduler_test_migration_process) !=
            PROCESS_RUNNABLE) {
      record_failure(1ULL << 12);
    }

    riscv_memory_fence();
    scheduler_test_migration_allow_hart_one = 1;
    wait_for_counter(&scheduler_test_migration_done, 1);

    if (process_state_read(
            scheduler_test_migration_process) !=
            PROCESS_ZOMBIE ||
        scheduler_test_migration_process->exit_status !=
            0x51) {
      record_failure(1ULL << 13);
    }

    process_reap(scheduler_test_migration_process);
    scheduler_test_migration_process =
        (struct process *)0;
    if (memory_free_pages() !=
        scheduler_test_initial_free_pages) {
      record_failure(1ULL << 14);
    }

    create_worker_tasks();
    riscv_memory_fence();
    scheduler_test_work_start = 1;
  } else if (hart_id == 1) {
    wait_for_counter(
        &scheduler_test_migration_allow_hart_one,
        1);
    if (scheduler_run_once() != 1) {
      record_failure(1ULL << 15);
    }
    riscv_memory_fence();
    scheduler_test_migration_done = 1;
    wait_for_counter(&scheduler_test_work_start, 1);
  } else {
    wait_for_counter(&scheduler_test_work_start, 1);
  }

  if (scheduler_run_once() != 1) {
    record_failure(1ULL << 16);
  }
  riscv_memory_fence();
  (void)atomic_add(&scheduler_test_first_dispatches, 1);

  if (hart_id == 0) {
    wait_for_counter(&scheduler_test_first_dispatches,
                     MINIRV_SCHEDULER_TEST_HARTS);
    riscv_memory_fence();
    scheduler_test_continue = 1;
  } else {
    wait_for_counter(&scheduler_test_continue, 1);
  }

  while (process_count_state(PROCESS_ZOMBIE) !=
         MINIRV_SCHEDULER_TEST_TASKS) {
    (void)scheduler_run_once();
  }

  riscv_memory_fence();
  (void)atomic_add(&scheduler_test_quiescent_harts, 1);

  if (hart_id == 0) {
    wait_for_counter(&scheduler_test_quiescent_harts,
                     MINIRV_SCHEDULER_TEST_HARTS);

    if (scheduler_test_workers_finished !=
        MINIRV_SCHEDULER_TEST_TASKS) {
      record_failure(1ULL << 17);
    }

    validate_workers();
    reap_workers();

    if (scheduler_run_once() != 0 ||
        process_current() != (struct process *)0 ||
        process_count_state(PROCESS_UNUSED) !=
            MINIRV_PROCESS_TABLE_CAPACITY ||
        memory_free_pages() !=
            scheduler_test_initial_free_pages) {
      record_failure(1ULL << 18);
    }

#ifdef MINIRV_SCHEDULER_TEST_FORCE_FAILURE
    record_failure(1ULL << 19);
#endif

    finish_test(scheduler_test_failures != 0);
  }

  wait_forever();
}
