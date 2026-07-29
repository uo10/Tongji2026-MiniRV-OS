#include "../process_internal.h"
#include "../../../include/api/core/memory.h"
#include "../../../include/api/core/process.h"
#include "../../../include/base/constants.h"
#include "../../arch/riscv/csr.h"
#include "../../sync/sync_internal.h"
#include "../../vm/vm_internal.h"

#ifndef MINIRV_PROCESS_TEST_HARTS
#define MINIRV_PROCESS_TEST_HARTS 4
#endif

#define MINIRV_QEMU_TEST_ADDRESS 0x00100000ULL
#define MINIRV_QEMU_TEST_PASS 0x00005555U
#define MINIRV_QEMU_TEST_FAIL 0x00013333U

static volatile u64 process_test_start;
static volatile u64 process_test_allocated;
static volatile u64 process_test_state_start;
static volatile u64 process_test_sleeping;
static volatile u64 process_test_wakeup_complete;
static volatile u64 process_test_wakeup_checked;
static volatile u64 process_test_migration_start;
static volatile u64 process_test_migration_ready;
static volatile u64 process_test_migration_done;
static volatile u64 process_test_migration_arrived;
static volatile u64 process_test_final_start;
static volatile u64 process_test_reaped;
static volatile u64 process_test_failures;
static u64 process_test_initial_free_pages;
static u64 process_test_channels[2];
static struct process *
    process_test_processes[MINIRV_PROCESS_TEST_HARTS];
static struct process *
    process_test_exhaustion[MINIRV_PROCESS_TABLE_CAPACITY];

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
      : "r"(&process_test_failures), "r"(failure_mask)
      : "memory");

  (void)previous;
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

static void validate_allocated_process(u32 hart_id)
{
  struct process *process =
      process_test_processes[hart_id];
  void *kernel_stack;
  vaddr_t kernel_stack_top;

  if (process == (struct process *)0) {
    record_failure(1ULL << 0);
    return;
  }

  kernel_stack = process_kernel_stack_base(process);
  kernel_stack_top = process_kernel_stack_top(process);

  if (process_state_read(process) != PROCESS_EMBRYO ||
      process_parent_id(process) != 0 ||
      process->id <= 0 ||
      process->address_space ==
          (struct address_space *)0 ||
      process->io != (struct process_io *)0 ||
      kernel_stack == (void *)0 ||
      ((vaddr_t)kernel_stack &
       (MINIRV_PAGE_SIZE - 1ULL)) != 0 ||
      kernel_stack_top !=
          (vaddr_t)kernel_stack + MINIRV_PAGE_SIZE) {
    record_failure(1ULL << 1);
    return;
  }

  ((u64 *)kernel_stack)[0] =
      0x50524f4300000000ULL + hart_id;
  process_make_runnable(process);
}

static void validate_unique_initial_processes(void)
{
  u32 left;
  u32 right;

  for (left = 0;
       left < MINIRV_PROCESS_TEST_HARTS;
       ++left) {
    for (right = left + 1;
         right < MINIRV_PROCESS_TEST_HARTS;
         ++right) {
      struct process *left_process =
          process_test_processes[left];
      struct process *right_process =
          process_test_processes[right];

      if (left_process == (struct process *)0 ||
          right_process == (struct process *)0 ||
          left_process == right_process ||
          left_process->id == right_process->id ||
          left_process->address_space ==
              right_process->address_space ||
          process_kernel_stack_base(left_process) ==
              process_kernel_stack_base(right_process)) {
        record_failure(1ULL << 2);
      }
    }
  }
}

static void validate_parent_relationship(void)
{
  struct process *parent = process_test_processes[0];
  struct process *child;
  u64 pages_before_child = memory_free_pages();

  if (parent == (struct process *)0) {
    record_failure(1ULL << 3);
    return;
  }

  child = process_allocate(parent);
  if (child == (struct process *)0) {
    record_failure(1ULL << 4);
    return;
  }

  if (process_parent_id(child) != parent->id ||
      process_state_read(child) != PROCESS_EMBRYO) {
    record_failure(1ULL << 4);
  }

  process_abort(child);
  if (memory_free_pages() != pages_before_child) {
    record_failure(1ULL << 5);
  }
}

static void validate_current_process(u32 hart_id)
{
  struct process *process =
      process_test_processes[hart_id];

  process_attach_current(process);

  if (process_current() != process ||
      process_current_id() != process->id ||
      process_current_address_space() !=
          process->address_space ||
      process_current_io() != (struct process_io *)0 ||
      ((u64 *)process_kernel_stack_base(process))[0] !=
          0x50524f4300000000ULL + hart_id) {
    record_failure(1ULL << 6);
  }

  if (process_detach_current(
          PROCESS_SLEEPING,
          &process_test_channels[hart_id % 2U]) !=
      process) {
    record_failure(1ULL << 7);
  }

  if (process_current() != (struct process *)0 ||
      process_current_id() != 0 ||
      process_current_address_space() !=
          (struct address_space *)0 ||
      process_current_io() != (struct process_io *)0 ||
      process_state_read(process) != PROCESS_SLEEPING) {
    record_failure(1ULL << 8);
  }
}

static void validate_wakeup(u32 hart_id)
{
  struct process *process =
      process_test_processes[hart_id];

  if (process_state_read(process) != PROCESS_RUNNABLE) {
    record_failure(1ULL << 9);
  }
}

static void validate_cross_hart_migration(u32 hart_id)
{
  struct process *process = process_test_processes[0];

  if (hart_id == 0) {
    process_attach_current(process);
    (void)process_detach_current(PROCESS_RUNNABLE,
                                 (void *)0);
    riscv_memory_fence();
    process_test_migration_ready = 1;

    while (process_test_migration_done == 0) {
      __asm__ volatile("nop");
    }
    riscv_memory_fence();
  } else if (hart_id == 1) {
    while (process_test_migration_ready == 0) {
      __asm__ volatile("nop");
    }
    riscv_memory_fence();

    process_attach_current(process);
    if (process_current() != process ||
        process_current_id() != process->id) {
      record_failure(1ULL << 10);
    }
    (void)process_detach_current(PROCESS_RUNNABLE,
                                 (void *)0);
    riscv_memory_fence();
    process_test_migration_done = 1;
  }
}

static void finish_process_lifecycle(u32 hart_id)
{
  struct process *process =
      process_test_processes[hart_id];

  process_attach_current(process);
  if (process_detach_current(PROCESS_ZOMBIE,
                             (void *)0) != process ||
      process_state_read(process) != PROCESS_ZOMBIE) {
    record_failure(1ULL << 11);
  }

  process_reap(process);
}

static void validate_table_exhaustion(void)
{
  u32 capacity = process_table_capacity();
  u32 index;
  u32 previous;

  if (capacity != MINIRV_PROCESS_TABLE_CAPACITY ||
      process_count_state(PROCESS_UNUSED) != capacity) {
    record_failure(1ULL << 12);
    return;
  }

  for (index = 0; index < capacity; ++index) {
    struct process *process = process_allocate(
        (struct process *)0);

    process_test_exhaustion[index] = process;
    if (process == (struct process *)0 ||
        process_state_read(process) != PROCESS_EMBRYO) {
      record_failure(1ULL << 13);
      break;
    }

    for (previous = 0;
         previous < index;
         ++previous) {
      if (process_test_exhaustion[previous]->id ==
          process->id) {
        record_failure(1ULL << 14);
      }
    }
  }

  if (index == capacity &&
      process_allocate((struct process *)0) !=
          (struct process *)0) {
    record_failure(1ULL << 15);
  }

  if (process_count_state(PROCESS_EMBRYO) != index) {
    record_failure(1ULL << 16);
  }

  while (index > 0) {
    --index;
    process_abort(process_test_exhaustion[index]);
    process_test_exhaustion[index] =
        (struct process *)0;
  }

  if (process_count_state(PROCESS_UNUSED) != capacity ||
      memory_free_pages() !=
          process_test_initial_free_pages) {
    record_failure(1ULL << 17);
  }
}

static void validate_allocation_rollback(void)
{
  void *held_pages = (void *)0;
  void *page;

  while ((page = page_alloc()) != (void *)0) {
    *(void **)page = held_pages;
    held_pages = page;
  }

  if (held_pages == (void *)0 ||
      memory_free_pages() != 0) {
    record_failure(1ULL << 20);
    return;
  }

  if (process_allocate((struct process *)0) !=
          (struct process *)0 ||
      process_count_state(PROCESS_UNUSED) !=
          MINIRV_PROCESS_TABLE_CAPACITY) {
    record_failure(1ULL << 21);
  }

  page = held_pages;
  held_pages = *(void **)page;
  page_free(page);

  if (memory_free_pages() != 1 ||
      process_allocate((struct process *)0) !=
          (struct process *)0 ||
      memory_free_pages() != 1 ||
      process_count_state(PROCESS_UNUSED) !=
          MINIRV_PROCESS_TABLE_CAPACITY) {
    record_failure(1ULL << 22);
  }

  while (held_pages != (void *)0) {
    void *next = *(void **)held_pages;

    page_free(held_pages);
    held_pages = next;
  }

  if (memory_free_pages() !=
      process_test_initial_free_pages) {
    record_failure(1ULL << 23);
  }
}

static void run_fail_stop_case(u32 hart_id)
{
#if defined(MINIRV_PROCESS_TEST_DOUBLE_ATTACH)
  if (hart_id == 0) {
    struct process *first =
        process_allocate((struct process *)0);
    struct process *second =
        process_allocate((struct process *)0);

    if (first == (struct process *)0 ||
        second == (struct process *)0) {
      finish_test(1);
    }

    process_make_runnable(first);
    process_make_runnable(second);
    process_attach_current(first);
    process_attach_current(second);
  }
  wait_forever();
#elif defined(MINIRV_PROCESS_TEST_REAP_RUNNING)
  if (hart_id == 0) {
    struct process *process =
        process_allocate((struct process *)0);

    if (process == (struct process *)0) {
      finish_test(1);
    }

    process_make_runnable(process);
    process_attach_current(process);
    process_reap(process);
  }
  wait_forever();
#elif defined(MINIRV_PROCESS_TEST_INVALID_SLEEP)
  if (hart_id == 0) {
    struct process *process =
        process_allocate((struct process *)0);

    if (process == (struct process *)0) {
      finish_test(1);
    }

    process_make_runnable(process);
    process_attach_current(process);
    (void)process_detach_current(PROCESS_SLEEPING,
                                 (void *)0);
  }
  wait_forever();
#else
  (void)hart_id;
#endif
}

__attribute__((noreturn))
void kernel_main(u64 hart_id, paddr_t device_tree_address)
{
  if (hart_id >= MINIRV_PROCESS_TEST_HARTS ||
      device_tree_address == 0) {
    wait_forever();
  }

  sync_cpu_init();

#ifdef MINIRV_PROCESS_TEST_UNINITIALIZED
  if (hart_id == 0) {
    (void)process_current();
  }
  wait_forever();
#endif

  if (hart_id == 0) {
    memory_system_init();
    vm_system_init();
    process_system_init();
    process_test_initial_free_pages =
        memory_free_pages();
    riscv_memory_fence();
    process_test_start = 1;
  } else {
    while (process_test_start == 0) {
      __asm__ volatile("nop");
    }
    riscv_memory_fence();
  }

  vm_cpu_init();

  run_fail_stop_case((u32)hart_id);

  process_test_processes[hart_id] =
      process_allocate((struct process *)0);
  validate_allocated_process((u32)hart_id);
  riscv_memory_fence();
  (void)atomic_add(&process_test_allocated, 1);

  if (hart_id == 0) {
    wait_for_counter(&process_test_allocated,
                     MINIRV_PROCESS_TEST_HARTS);
    validate_unique_initial_processes();
    validate_parent_relationship();
    riscv_memory_fence();
    process_test_state_start = 1;
  } else {
    while (process_test_state_start == 0) {
      __asm__ volatile("nop");
    }
    riscv_memory_fence();
  }

  validate_current_process((u32)hart_id);
  riscv_memory_fence();
  (void)atomic_add(&process_test_sleeping, 1);

  if (hart_id == 0) {
    wait_for_counter(&process_test_sleeping,
                     MINIRV_PROCESS_TEST_HARTS);
    process_wakeup(&process_test_channels[0]);
    process_wakeup(&process_test_channels[1]);
    riscv_memory_fence();
    process_test_wakeup_complete = 1;
  } else {
    while (process_test_wakeup_complete == 0) {
      __asm__ volatile("nop");
    }
    riscv_memory_fence();
  }

  validate_wakeup((u32)hart_id);
  riscv_memory_fence();
  (void)atomic_add(&process_test_wakeup_checked, 1);

  if (hart_id == 0) {
    wait_for_counter(&process_test_wakeup_checked,
                     MINIRV_PROCESS_TEST_HARTS);
    riscv_memory_fence();
    process_test_migration_start = 1;
  } else {
    while (process_test_migration_start == 0) {
      __asm__ volatile("nop");
    }
    riscv_memory_fence();
  }

  validate_cross_hart_migration((u32)hart_id);
  riscv_memory_fence();
  (void)atomic_add(&process_test_migration_arrived, 1);

  if (hart_id == 0) {
    wait_for_counter(&process_test_migration_arrived,
                     MINIRV_PROCESS_TEST_HARTS);
    riscv_memory_fence();
    process_test_final_start = 1;
  } else {
    while (process_test_final_start == 0) {
      __asm__ volatile("nop");
    }
    riscv_memory_fence();
  }

  finish_process_lifecycle((u32)hart_id);
  riscv_memory_fence();
  (void)atomic_add(&process_test_reaped, 1);

  if (hart_id == 0) {
    wait_for_counter(&process_test_reaped,
                     MINIRV_PROCESS_TEST_HARTS);

    if (memory_free_pages() !=
        process_test_initial_free_pages) {
      record_failure(1ULL << 18);
    }

    validate_table_exhaustion();
    validate_allocation_rollback();

#ifdef MINIRV_PROCESS_TEST_FORCE_FAILURE
    record_failure(1ULL << 19);
#endif

    finish_test(process_test_failures != 0);
  }

  wait_forever();
}
