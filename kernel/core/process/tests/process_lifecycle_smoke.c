#include "../process_internal.h"
#include "../../../include/api/core/memory.h"
#include "../../../include/api/core/process.h"
#include "../../../include/api/core/scheduler.h"
#include "../../../include/api/core/usercopy.h"
#include "../../../include/base/constants.h"
#include "../../../include/base/error.h"
#include "../../arch/riscv/csr.h"
#include "../../scheduler/scheduler_internal.h"
#include "../../sync/sync_internal.h"
#include "../../vm/vm_internal.h"

#ifndef MINIRV_PROCESS_LIFECYCLE_TEST_HARTS
#define MINIRV_PROCESS_LIFECYCLE_TEST_HARTS 4
#endif

#define MINIRV_LIFECYCLE_STATUS_ADDRESS 0x4000ULL
#define MINIRV_LIFECYCLE_INVALID_ADDRESS \
  VM_SV39_MAX_USER_ADDRESS
#define MINIRV_QEMU_TEST_ADDRESS 0x00100000ULL
#define MINIRV_QEMU_TEST_PASS 0x00005555U
#define MINIRV_QEMU_TEST_FAIL_SIGNATURE 0x00003333U

#if defined(MINIRV_LIFECYCLE_TEST_SLEEP_WITHOUT_LOCK) || \
    defined(MINIRV_LIFECYCLE_TEST_NULL_CHANNEL) || \
    defined(MINIRV_LIFECYCLE_TEST_WAIT_WITH_LOCK) || \
    defined(MINIRV_LIFECYCLE_TEST_EXIT_WITH_LOCK) || \
    defined(MINIRV_LIFECYCLE_TEST_IO_CONTEXT) || \
    defined(MINIRV_LIFECYCLE_TEST_EXIT_WITH_CHILD)
#define MINIRV_LIFECYCLE_FAIL_STOP_CASE
#endif

static volatile u64 lifecycle_test_ready;
static struct spinlock lifecycle_test_lock;
static u64 lifecycle_test_channel;

#ifndef MINIRV_LIFECYCLE_FAIL_STOP_CASE
static volatile u64 lifecycle_test_quiescent_harts;
static volatile u64 lifecycle_test_failures;
static volatile u64 lifecycle_test_parent_waiting_seen;
static volatile u64 lifecycle_test_parent_complete;
static volatile u64 lifecycle_test_sleeper_ready;
static volatile u64 lifecycle_test_sleeper_complete;
static volatile u64 lifecycle_test_waker_complete;
static volatile i32 lifecycle_test_wait_result;
static volatile i32 lifecycle_test_wait_status;
static u64 lifecycle_test_initial_free_pages;
static struct process *lifecycle_test_parent;
static struct process *lifecycle_test_child;
static struct process *lifecycle_test_sleeper;
static struct process *lifecycle_test_waker;
#endif

#ifndef MINIRV_LIFECYCLE_FAIL_STOP_CASE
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

static void record_failure(u64 failure_mask)
{
  (void)atomic_or(&lifecycle_test_failures,
                  failure_mask);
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
static void finish_test(i32 failed)
{
  volatile u32 *test_device =
      (volatile u32 *)(vaddr_t)MINIRV_QEMU_TEST_ADDRESS;
  u32 result = MINIRV_QEMU_TEST_PASS;

  if (failed > 0) {
    result =
        ((u32)failed << 16) |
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

static struct process *create_scheduled_process(
    struct process *parent,
    scheduler_process_entry_t entry,
    void *argument)
{
  struct process *process = process_allocate(parent);

  if (process == (struct process *)0) {
    return (struct process *)0;
  }

  scheduler_prepare_process(process, entry, argument);
  process_make_runnable(process);
  return process;
}

#ifdef MINIRV_LIFECYCLE_FAIL_STOP_CASE
static void lifecycle_fail_stop_entry(void *argument)
{
  struct process *current = process_current();

  (void)argument;
  (void)current;
  (void)&lifecycle_test_lock;
  (void)&lifecycle_test_channel;

#if defined(MINIRV_LIFECYCLE_TEST_SLEEP_WITHOUT_LOCK)
  process_sleep(&lifecycle_test_channel,
                &lifecycle_test_lock);
#elif defined(MINIRV_LIFECYCLE_TEST_NULL_CHANNEL)
  spinlock_acquire(&lifecycle_test_lock);
  process_sleep((void *)0, &lifecycle_test_lock);
#elif defined(MINIRV_LIFECYCLE_TEST_WAIT_WITH_LOCK)
  spinlock_acquire(&lifecycle_test_lock);
  (void)process_wait(0);
#elif defined(MINIRV_LIFECYCLE_TEST_EXIT_WITH_LOCK)
  spinlock_acquire(&lifecycle_test_lock);
  process_exit(1);
#elif defined(MINIRV_LIFECYCLE_TEST_IO_CONTEXT)
  if (current == (struct process *)0) {
    finish_test(1);
  }
  spinlock_acquire(&current->lock);
  current->io =
      (struct process_io *)(vaddr_t)1;
  spinlock_release(&current->lock);
  process_exit(1);
#elif defined(MINIRV_LIFECYCLE_TEST_EXIT_WITH_CHILD)
  if (current == (struct process *)0 ||
      process_allocate(current) ==
          (struct process *)0) {
    finish_test(1);
  }
  process_exit(1);
#endif

  finish_test(1);
}
#else
static void lifecycle_child_entry(void *argument)
{
  struct process *parent =
      (struct process *)argument;

  while (process_state_read(parent) !=
         PROCESS_SLEEPING) {
    scheduler_yield();
  }

  lifecycle_test_parent_waiting_seen = 1;
  riscv_memory_fence();
  process_exit(-37);
}

static void lifecycle_parent_entry(void *argument)
{
  struct process *parent = process_current();
  struct process *child;
  process_id_t expected_child_id;
  i32 copied_status = 0;
  i32 result;

  (void)argument;
  child = create_scheduled_process(
      parent,
      lifecycle_child_entry,
      parent);
  if (child == (struct process *)0) {
    record_failure(1ULL << 0);
    process_exit(1);
  }

  lifecycle_test_child = child;
  expected_child_id = child->id;
  riscv_memory_fence();

  result = process_wait(
      MINIRV_LIFECYCLE_INVALID_ADDRESS);
  if (result != MINIRV_EFAULT ||
      process_state_read(child) != PROCESS_ZOMBIE) {
    record_failure(1ULL << 1);
  }

  result = process_wait(
      MINIRV_LIFECYCLE_STATUS_ADDRESS);
  lifecycle_test_wait_result = result;
  if (result != expected_child_id) {
    record_failure(1ULL << 2);
  }

  if (copy_from_user(
          process_current_address_space(),
          &copied_status,
          MINIRV_LIFECYCLE_STATUS_ADDRESS,
          sizeof(copied_status)) != MINIRV_OK ||
      copied_status != -37) {
    record_failure(1ULL << 3);
  }
  lifecycle_test_wait_status = copied_status;

  if (process_wait(0) != MINIRV_ENOENT) {
    record_failure(1ULL << 4);
  }

  lifecycle_test_parent_complete = 1;
  riscv_memory_fence();
  process_exit(0x201);
}

static void lifecycle_sleeper_entry(void *argument)
{
  (void)argument;

  spinlock_acquire(&lifecycle_test_lock);
  lifecycle_test_sleeper_ready = 1;
  riscv_memory_fence();
  process_sleep(&lifecycle_test_channel,
                &lifecycle_test_lock);

  if (spinlock_holding(&lifecycle_test_lock) == 0) {
    record_failure(1ULL << 5);
  }

  lifecycle_test_sleeper_complete = 1;
  spinlock_release(&lifecycle_test_lock);
  process_exit(0x301);
}

static void lifecycle_waker_entry(void *argument)
{
  struct process *sleeper =
      (struct process *)argument;

  while (lifecycle_test_sleeper_ready == 0 ||
         process_state_read(sleeper) !=
             PROCESS_SLEEPING) {
    scheduler_yield();
  }

  spinlock_acquire(&lifecycle_test_lock);
  process_wakeup(&lifecycle_test_channel);
  if (process_state_read(sleeper) ==
      PROCESS_SLEEPING) {
    record_failure(1ULL << 6);
  }
  spinlock_release(&lifecycle_test_lock);

  lifecycle_test_waker_complete = 1;
  riscv_memory_fence();
  process_exit(0x302);
}

static void create_positive_processes(void)
{
  lifecycle_test_parent =
      process_allocate((struct process *)0);
  if (lifecycle_test_parent ==
      (struct process *)0) {
    finish_test(1);
  }

  if (address_space_allocate_user(
          lifecycle_test_parent->address_space,
          MINIRV_LIFECYCLE_STATUS_ADDRESS,
          MINIRV_PAGE_SIZE,
          VM_PAGE_READ | VM_PAGE_WRITE) != MINIRV_OK) {
    finish_test(1);
  }

  scheduler_prepare_process(
      lifecycle_test_parent,
      lifecycle_parent_entry,
      (void *)0);
  process_make_runnable(lifecycle_test_parent);

  lifecycle_test_sleeper =
      create_scheduled_process(
          (struct process *)0,
          lifecycle_sleeper_entry,
          (void *)0);
  if (lifecycle_test_sleeper ==
      (struct process *)0) {
    finish_test(1);
  }

  lifecycle_test_waker =
      create_scheduled_process(
          (struct process *)0,
          lifecycle_waker_entry,
          lifecycle_test_sleeper);
  if (lifecycle_test_waker ==
      (struct process *)0) {
    finish_test(1);
  }
}

static void validate_and_reap(void)
{
  if (lifecycle_test_parent_waiting_seen == 0 ||
      lifecycle_test_parent_complete == 0 ||
      lifecycle_test_sleeper_complete == 0 ||
      lifecycle_test_waker_complete == 0 ||
      lifecycle_test_wait_result <= 0 ||
      lifecycle_test_wait_status != -37 ||
      lifecycle_test_child == (struct process *)0) {
    record_failure(1ULL << 7);
  }

  if (lifecycle_test_parent->exit_status != 0x201 ||
      lifecycle_test_sleeper->exit_status != 0x301 ||
      lifecycle_test_waker->exit_status != 0x302) {
    record_failure(1ULL << 8);
  }

  process_reap(lifecycle_test_parent);
  process_reap(lifecycle_test_sleeper);
  process_reap(lifecycle_test_waker);

  if (process_count_state(PROCESS_UNUSED) !=
          MINIRV_PROCESS_TABLE_CAPACITY ||
      memory_free_pages() !=
          lifecycle_test_initial_free_pages) {
    record_failure(1ULL << 9);
  }

#ifdef MINIRV_PROCESS_LIFECYCLE_TEST_FORCE_FAILURE
  record_failure(1ULL << 10);
#endif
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
#endif

__attribute__((noreturn))
void kernel_main(u64 hart_id, paddr_t device_tree_address)
{
  if (hart_id >=
          MINIRV_PROCESS_LIFECYCLE_TEST_HARTS ||
      device_tree_address == 0) {
    wait_forever();
  }

  sync_cpu_init();

  if (hart_id == 0) {
    memory_system_init();
    vm_system_init();
    process_system_init();
    scheduler_system_init();
    spinlock_init(&lifecycle_test_lock,
                  "lifecycle-test");

#ifdef MINIRV_LIFECYCLE_FAIL_STOP_CASE
    if (create_scheduled_process(
            (struct process *)0,
            lifecycle_fail_stop_entry,
            (void *)0) ==
        (struct process *)0) {
      finish_test(1);
    }
#else
    lifecycle_test_initial_free_pages =
        memory_free_pages();
    create_positive_processes();
#endif

    riscv_memory_fence();
    lifecycle_test_ready = 1;
  } else {
    while (lifecycle_test_ready == 0) {
      __asm__ volatile("nop");
    }
    riscv_memory_fence();
  }

  vm_cpu_init();
  riscv_interrupt_enable();

#ifdef MINIRV_LIFECYCLE_FAIL_STOP_CASE
  if (hart_id == 0) {
    (void)scheduler_run_once();
    finish_test(1);
  }
  wait_forever();
#else
  while (process_state_read(lifecycle_test_parent) !=
             PROCESS_ZOMBIE ||
         process_state_read(lifecycle_test_sleeper) !=
             PROCESS_ZOMBIE ||
         process_state_read(lifecycle_test_waker) !=
             PROCESS_ZOMBIE) {
    (void)scheduler_run_once();
  }

  riscv_memory_fence();
  (void)atomic_add(&lifecycle_test_quiescent_harts,
                   1);

  if (hart_id == 0) {
    while (lifecycle_test_quiescent_harts !=
           MINIRV_PROCESS_LIFECYCLE_TEST_HARTS) {
      __asm__ volatile("nop");
    }
    riscv_memory_fence();

    validate_and_reap();
    finish_test(
        lifecycle_test_failures == 0
            ? 0
            : first_failure_code(
                  lifecycle_test_failures));
  }

  wait_forever();
#endif
}
