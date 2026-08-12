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

#ifndef MINIRV_PROCESS_REAPER_TEST_HARTS
#define MINIRV_PROCESS_REAPER_TEST_HARTS 4
#endif

#define MINIRV_REAPER_STATUS_ADDRESS 0x4000ULL
#define MINIRV_QEMU_TEST_ADDRESS 0x00100000ULL
#define MINIRV_QEMU_TEST_PASS 0x00005555U
#define MINIRV_QEMU_TEST_FAIL_SIGNATURE 0x00003333U

#if defined(MINIRV_REAPER_TEST_EXIT) || \
    defined(MINIRV_REAPER_TEST_DUPLICATE) || \
    defined(MINIRV_REAPER_TEST_INVALID) || \
    defined(MINIRV_REAPER_TEST_LOCKED)
#define MINIRV_REAPER_FAIL_STOP_CASE
#endif

static volatile u64 reaper_test_ready;
static struct spinlock reaper_test_lock;
static struct process *reaper_test_reaper;

#ifndef MINIRV_REAPER_FAIL_STOP_CASE
static u64 reaper_test_live_channel;
static u64 reaper_test_done_channel;
static volatile u64 reaper_test_quiescent_harts;
static volatile u64 reaper_test_failures;
static volatile u64 reaper_test_parent_exiting;
static volatile u64 reaper_test_live_ready;
static volatile u64 reaper_test_live_adopted;
static volatile u64 reaper_test_live_woken;
static volatile u64 reaper_test_done;
static volatile u64 reaper_test_reaped_mask;
static volatile u64 reaper_test_no_children_seen;
static u64 reaper_test_baseline_free_pages;
static struct process *reaper_test_parent;
static struct process *reaper_test_zombie_child;
static struct process *reaper_test_live_child;
static process_id_t reaper_test_parent_id;
static process_id_t reaper_test_zombie_child_id;
static process_id_t reaper_test_live_child_id;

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
  __asm__ volatile(
      "amoor.d zero, %1, (%0)"
      :
      : "r"(&reaper_test_failures), "r"(failure_mask)
      : "memory");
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
    result = ((u32)failed << 16) |
             MINIRV_QEMU_TEST_FAIL_SIGNATURE;
  }
  vm_cpu_disable();
  riscv_memory_fence();
  *test_device = result;
  riscv_memory_fence();
  wait_forever();
}

#ifndef MINIRV_REAPER_FAIL_STOP_CASE
static struct process *create_process(
    struct process *parent,
    scheduler_process_entry_t entry,
    void *argument)
{
  struct process *process = process_allocate(parent);

  if (process == (struct process *)0) {
    return (struct process *)0;
  }
  scheduler_prepare_process(process, entry, argument);
  return process;
}
#endif

#ifdef MINIRV_REAPER_FAIL_STOP_CASE
#ifdef MINIRV_REAPER_TEST_EXIT
static void reaper_exit_entry(void *argument)
{
  (void)argument;
  process_exit(1);
}
#endif

static void prepare_fail_stop_case(void)
{
  (void)&reaper_test_reaper;
#if defined(MINIRV_REAPER_TEST_INVALID)
  struct process *first = process_allocate((struct process *)0);
  struct process *second = process_allocate((struct process *)0);

  if (first == (struct process *)0 ||
      second == (struct process *)0) {
    finish_test(1);
  }
  process_register_system_reaper(second);
#else
  reaper_test_reaper = process_allocate((struct process *)0);
  if (reaper_test_reaper == (struct process *)0) {
    finish_test(1);
  }
#if defined(MINIRV_REAPER_TEST_LOCKED)
  spinlock_acquire(&reaper_test_lock);
#endif
  process_register_system_reaper(reaper_test_reaper);
#if defined(MINIRV_REAPER_TEST_DUPLICATE)
  process_register_system_reaper(reaper_test_reaper);
#elif defined(MINIRV_REAPER_TEST_EXIT)
  scheduler_prepare_process(
      reaper_test_reaper, reaper_exit_entry, (void *)0);
  process_make_runnable(reaper_test_reaper);
#endif
#endif
}
#else
static void record_reaped_process(
    process_id_t process_id,
    i32 status)
{
  u64 mask = 0;

  if (process_id == reaper_test_parent_id &&
      status == 0x501) {
    mask = 1ULL << 0;
  } else if (process_id == reaper_test_zombie_child_id &&
             status == -73) {
    mask = 1ULL << 1;
  } else if (process_id == reaper_test_live_child_id &&
             status == 0x503) {
    mask = 1ULL << 2;
  } else {
    record_failure(1ULL << 0);
    return;
  }

  if ((reaper_test_reaped_mask & mask) != 0) {
    record_failure(1ULL << 1);
  }
  reaper_test_reaped_mask |= mask;
}

static u64 atomic_exchange(volatile u64 *address, u64 value)
{
  u64 previous;

  __asm__ volatile(
      "amoswap.d %0, %2, (%1)"
      : "=r"(previous)
      : "r"(address), "r"(value)
      : "memory");
  return previous;
}

static void reaper_entry(void *argument)
{
  u32 index;

  if (argument != (void *)0 ||
      process_current() != reaper_test_reaper ||
      process_current_id() != 1) {
    record_failure(1ULL << 2);
  }

  for (index = 0; index < 3U; ++index) {
    i32 status = 0;
    i32 process_id = process_wait(
        MINIRV_REAPER_STATUS_ADDRESS);

    if (process_id <= 0 ||
        copy_from_user(
            process_current_address_space(),
            &status,
            MINIRV_REAPER_STATUS_ADDRESS,
            sizeof(status)) != MINIRV_OK) {
      record_failure(1ULL << 3);
      continue;
    }
    record_reaped_process(process_id, status);
  }

  if (process_wait(0) != MINIRV_ENOENT) {
    record_failure(1ULL << 4);
  } else {
    reaper_test_no_children_seen = 1;
  }

  spinlock_acquire(&reaper_test_lock);
  reaper_test_done = 1;
  riscv_memory_fence();
  process_sleep(&reaper_test_done_channel,
                &reaper_test_lock);
  spinlock_release(&reaper_test_lock);
  finish_test(1);
}

static void zombie_child_entry(void *argument)
{
  if (argument != reaper_test_parent ||
      process_current() != reaper_test_zombie_child ||
      process_parent_id(process_current()) !=
          reaper_test_parent_id) {
    record_failure(1ULL << 5);
  }
  process_exit(-73);
}

static void live_child_entry(void *argument)
{
  if (argument != reaper_test_parent ||
      process_current() != reaper_test_live_child) {
    record_failure(1ULL << 6);
  }

  spinlock_acquire(&reaper_test_lock);
  reaper_test_live_ready = 1;
  riscv_memory_fence();
  process_sleep(&reaper_test_live_channel,
                &reaper_test_lock);
  if (process_parent_id(process_current()) != 1) {
    record_failure(1ULL << 7);
  } else {
    reaper_test_live_adopted = 1;
  }
  spinlock_release(&reaper_test_lock);
  process_exit(0x503);
}

static void parent_entry(void *argument)
{
  if (argument != reaper_test_reaper ||
      process_current() != reaper_test_parent ||
      process_parent_id(process_current()) != 1) {
    record_failure(1ULL << 8);
  }

  while (process_state_read(reaper_test_reaper) !=
             PROCESS_SLEEPING ||
         process_state_read(reaper_test_zombie_child) !=
             PROCESS_ZOMBIE ||
         reaper_test_live_ready == 0 ||
         process_state_read(reaper_test_live_child) !=
             PROCESS_SLEEPING) {
    scheduler_yield();
  }

  reaper_test_parent_exiting = 1;
  riscv_memory_fence();
  process_exit(0x501);
}

static int prepare_positive_case(void)
{
  reaper_test_reaper = create_process(
      (struct process *)0, reaper_entry, (void *)0);
  if (reaper_test_reaper == (struct process *)0 ||
      address_space_allocate_user(
          reaper_test_reaper->address_space,
          MINIRV_REAPER_STATUS_ADDRESS,
          MINIRV_PAGE_SIZE,
          VM_PAGE_READ | VM_PAGE_WRITE) != MINIRV_OK) {
    return 0;
  }
  process_register_system_reaper(reaper_test_reaper);
  reaper_test_baseline_free_pages = memory_free_pages();

  reaper_test_parent = create_process(
      reaper_test_reaper, parent_entry,
      reaper_test_reaper);
  if (reaper_test_parent == (struct process *)0) {
    return 0;
  }
  reaper_test_zombie_child = create_process(
      reaper_test_parent, zombie_child_entry,
      reaper_test_parent);
  reaper_test_live_child = create_process(
      reaper_test_parent, live_child_entry,
      reaper_test_parent);
  if (reaper_test_zombie_child == (struct process *)0 ||
      reaper_test_live_child == (struct process *)0) {
    return 0;
  }

  reaper_test_parent_id = reaper_test_parent->id;
  reaper_test_zombie_child_id =
      reaper_test_zombie_child->id;
  reaper_test_live_child_id = reaper_test_live_child->id;
  process_make_runnable(reaper_test_reaper);
  process_make_runnable(reaper_test_parent);
  process_make_runnable(reaper_test_zombie_child);
  process_make_runnable(reaper_test_live_child);
  return 1;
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

static void validate_positive_case(void)
{
  if (reaper_test_parent_exiting == 0 ||
      reaper_test_live_woken == 0 ||
      reaper_test_live_adopted == 0 ||
      reaper_test_done == 0 ||
      reaper_test_no_children_seen == 0 ||
      reaper_test_reaped_mask != 0x7ULL ||
      process_parent_id(reaper_test_reaper) != 0 ||
      process_state_read(reaper_test_reaper) !=
          PROCESS_SLEEPING ||
      process_count_state(PROCESS_SLEEPING) != 1U ||
      process_count_state(PROCESS_UNUSED) !=
          MINIRV_PROCESS_TABLE_CAPACITY - 1U ||
      memory_free_pages() !=
          reaper_test_baseline_free_pages) {
    record_failure(1ULL << 9);
  }
#ifdef MINIRV_REAPER_TEST_FORCE_FAILURE
  record_failure(1ULL << 10);
#endif
}
#endif

__attribute__((noreturn))
void kernel_main(u64 hart_id, paddr_t device_tree_address)
{
  if (hart_id >= MINIRV_PROCESS_REAPER_TEST_HARTS ||
      device_tree_address == 0) {
    wait_forever();
  }

  sync_cpu_init();
  if (hart_id == 0) {
    memory_system_init();
    vm_system_init();
    process_system_init();
    scheduler_system_init();
    spinlock_init(&reaper_test_lock, "reaper-test");
#ifdef MINIRV_REAPER_FAIL_STOP_CASE
    prepare_fail_stop_case();
#else
    if (prepare_positive_case() == 0) {
      finish_test(1);
    }
#endif
    riscv_memory_fence();
    reaper_test_ready = 1;
  } else {
    while (reaper_test_ready == 0) {
      __asm__ volatile("nop");
    }
    riscv_memory_fence();
  }

  vm_cpu_init();
  riscv_interrupt_enable();

#ifdef MINIRV_REAPER_FAIL_STOP_CASE
#ifdef MINIRV_REAPER_TEST_EXIT
  if (hart_id == 0) {
    (void)scheduler_run_once();
    finish_test(1);
  }
#endif
  wait_forever();
#else
  while (reaper_test_done == 0 ||
         process_state_read(reaper_test_reaper) !=
             PROCESS_SLEEPING) {
    (void)scheduler_run_once();
    if (reaper_test_parent_exiting != 0 &&
        reaper_test_live_woken == 0 &&
        process_parent_id(reaper_test_live_child) == 1 &&
        process_state_read(reaper_test_live_child) ==
            PROCESS_SLEEPING) {
      if (atomic_exchange(&reaper_test_live_woken, 1) == 0) {
        process_wakeup(&reaper_test_live_channel);
      }
    }
  }

  (void)atomic_add(&reaper_test_quiescent_harts, 1);
  if (hart_id == 0) {
    while (reaper_test_quiescent_harts !=
           MINIRV_PROCESS_REAPER_TEST_HARTS) {
      __asm__ volatile("nop");
    }
    riscv_memory_fence();
    validate_positive_case();
    finish_test(
        reaper_test_failures == 0
            ? 0
            : first_failure_code(reaper_test_failures));
  }
  wait_forever();
#endif
}
