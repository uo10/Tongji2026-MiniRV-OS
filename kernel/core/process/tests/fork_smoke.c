#include "../process_internal.h"
#include "fork_process_io_double.h"
#include "../../../include/api/core/memory.h"
#include "../../../include/api/core/process.h"
#include "../../../include/api/core/scheduler.h"
#include "../../../include/api/core/syscall.h"
#include "../../../include/api/core/trap.h"
#include "../../../include/api/core/usercopy.h"
#include "../../../include/base/constants.h"
#include "../../../include/base/error.h"
#include "../../arch/riscv/csr.h"
#include "../../interrupt/interrupt_internal.h"
#include "../../scheduler/scheduler_internal.h"
#include "../../sync/sync_internal.h"
#include "../../trap/trap_frame.h"
#include "../../trap/trap_internal.h"
#include "../../trap/user_trap_internal.h"
#include "../../vm/vm_internal.h"

#ifndef MINIRV_FORK_TEST_HARTS
#define MINIRV_FORK_TEST_HARTS 4
#endif

#define FORK_TEST_CODE_ADDRESS 0x1000ULL
#define FORK_TEST_DATA_ADDRESS 0x3000ULL
#define FORK_TEST_STACK_ADDRESS 0x5000ULL
#define FORK_TEST_STACK_TOP \
  (FORK_TEST_STACK_ADDRESS + MINIRV_PAGE_SIZE)
#define FORK_TEST_INITIAL_VALUE 0x0102030405060708ULL
#define FORK_TEST_PARENT_VALUE 0x1111222233334444ULL
#define FORK_TEST_CHILD_VALUE 0x5555666677778888ULL

#define FORK_TEST_SYSCALL_FORK 110U
#define FORK_TEST_SYSCALL_WAIT 111U
#define FORK_TEST_SYSCALL_REPORT 112U
#define FORK_TEST_SYSCALL_EXIT 113U

#define FORK_TEST_ROLE_CHILD 1
#define FORK_TEST_ROLE_PARENT 2
#define FORK_TEST_ROLE_ERROR 3
#define FORK_TEST_ROLE_FAILURE 4

#define MINIRV_QEMU_TEST_ADDRESS 0x00100000ULL
#define MINIRV_QEMU_TEST_PASS 0x00005555U
#define MINIRV_QEMU_TEST_FAIL_SIGNATURE 0x00003333U

#if defined(MINIRV_FORK_TEST_NO_CURRENT) || \
    defined(MINIRV_FORK_TEST_LOCKED)
#define MINIRV_FORK_FAIL_STOP_CASE
#endif

#if defined(MINIRV_FORK_TEST_IO_FAILURE) || \
    defined(MINIRV_FORK_TEST_TRAP_OOM)
#define MINIRV_FORK_EXPECT_ERROR
#endif

extern void fork_test_program_start(void);
extern void fork_test_program_end(void);

static volatile u64 fork_test_ready;
static volatile u64 fork_test_quiescent_harts;
static volatile u64 fork_test_failures;
static volatile u64 fork_test_child_reports;
static volatile u64 fork_test_parent_reports;
static volatile u64 fork_test_error_reports;
static volatile u64 fork_test_exit_calls;
static volatile process_id_t fork_test_child_pid;
static struct process *fork_test_parent;
static struct process_io *fork_test_parent_io;
static process_id_t fork_test_parent_pid;
static u64 fork_test_initial_free_pages;
static u64 fork_test_free_before_call;
static void *fork_test_held_pages;
static struct spinlock fork_test_lock;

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
  (void)atomic_or(&fork_test_failures, failure_mask);
}

static void wait_for_counter(volatile u64 *counter,
                             u64 expected)
{
  while (*counter < expected) {
    __asm__ volatile("nop");
  }
  riscv_memory_fence();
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

static i64 fork_handler(void)
{
  return process_fork();
}

static i64 wait_handler(void)
{
  return process_wait(0);
}

static i64 report_handler(void)
{
  struct process *current = process_current();
  struct process_io *current_io = process_current_io();
  struct address_space *space =
      process_current_address_space();
  u64 data_value = 0;
  i32 role = 0;
  i32 error_value = 0;
  i32 reported_child_pid = 0;

  if (current == (struct process *)0 ||
      space == (struct address_space *)0 ||
      syscall_get_i32(0, &role) != MINIRV_OK ||
      syscall_get_i32(1, &error_value) != MINIRV_OK ||
      syscall_get_i32(2, &reported_child_pid) !=
          MINIRV_OK ||
      copy_from_user(
          space,
          &data_value,
          FORK_TEST_DATA_ADDRESS,
          sizeof(data_value)) != MINIRV_OK) {
    record_failure(1ULL << 0);
    return MINIRV_EFAULT;
  }

  if (role == FORK_TEST_ROLE_CHILD) {
#ifdef MINIRV_FORK_EXPECT_ERROR
    record_failure(1ULL << 1);
#else
    if (data_value != FORK_TEST_CHILD_VALUE ||
        current_io == (struct process_io *)0 ||
        current_io == fork_test_parent_io ||
        process_parent_id(current) !=
            fork_test_parent_pid ||
        process_current_id() <= 0) {
      record_failure(1ULL << 2);
    }
    fork_test_child_pid = process_current_id();
    riscv_memory_fence();
    (void)atomic_add(&fork_test_child_reports, 1);
#endif
  } else if (role == FORK_TEST_ROLE_PARENT) {
#ifdef MINIRV_FORK_EXPECT_ERROR
    record_failure(1ULL << 3);
#else
    riscv_memory_fence();
    if (data_value != FORK_TEST_PARENT_VALUE ||
        current_io != fork_test_parent_io ||
        process_current_id() != fork_test_parent_pid ||
        reported_child_pid <= 0 ||
        reported_child_pid != fork_test_child_pid) {
      record_failure(1ULL << 4);
    }
    (void)atomic_add(&fork_test_parent_reports, 1);
#endif
  } else if (role == FORK_TEST_ROLE_ERROR) {
#ifndef MINIRV_FORK_EXPECT_ERROR
    record_failure(1ULL << 5);
#else
    if (error_value != MINIRV_ENOMEM ||
        data_value != FORK_TEST_INITIAL_VALUE ||
        current_io != fork_test_parent_io ||
        process_count_state(PROCESS_EMBRYO) != 0 ||
        process_count_state(PROCESS_RUNNABLE) != 0 ||
        memory_free_pages() !=
            fork_test_free_before_call ||
        fork_test_io_clone_count() != 1 ||
        fork_test_io_live_count() != 1) {
      record_failure(1ULL << 6);
    }
#ifdef MINIRV_FORK_TEST_IO_FAILURE
    if (fork_test_io_destroy_count() != 0) {
      record_failure(1ULL << 7);
    }
#else
    if (fork_test_io_destroy_count() != 1) {
      record_failure(1ULL << 7);
    }
#endif
    (void)atomic_add(&fork_test_error_reports, 1);
#endif
  } else {
    record_failure(1ULL << 8);
    finish_test(9);
  }

  return MINIRV_OK;
}

static i64 exit_handler(void)
{
  i32 status;

  if (syscall_get_i32(0, &status) != MINIRV_OK) {
    record_failure(1ULL << 9);
    status = -1;
  }

  (void)atomic_add(&fork_test_exit_calls, 1);
  process_exit(status);
  trap_fail_stop();
}

__attribute__((unused))
static int hold_pages_until(u64 target_free_pages)
{
  while (memory_free_pages() > target_free_pages) {
    void *page = page_alloc();

    if (page == (void *)0) {
      return 0;
    }
    *(void **)page = fork_test_held_pages;
    fork_test_held_pages = page;
  }

  return memory_free_pages() == target_free_pages;
}

static void release_held_pages(void)
{
  while (fork_test_held_pages != (void *)0) {
    void *page = fork_test_held_pages;

    fork_test_held_pages = *(void **)page;
    page_free(page);
  }
}

static int configure_failure_case(void)
{
#ifdef MINIRV_FORK_TEST_IO_FAILURE
  fork_test_io_fail_next_clone();
#elif defined(MINIRV_FORK_TEST_TRAP_OOM)
  struct address_space *probe =
      (struct address_space *)0;
  u64 before_probe = memory_free_pages();
  u64 clone_pages;
  u64 target_pages;

  if (address_space_clone_user(
          fork_test_parent->address_space,
          &probe) != MINIRV_OK ||
      probe == (struct address_space *)0) {
    return 0;
  }

  clone_pages = before_probe - memory_free_pages();
  address_space_destroy(probe);
  if (clone_pages == 0 ||
      memory_free_pages() != before_probe) {
    return 0;
  }

  target_pages = clone_pages + 2ULL;
  if (target_pages >= memory_free_pages() ||
      hold_pages_until(target_pages) == 0) {
    return 0;
  }
#endif

  fork_test_free_before_call = memory_free_pages();
  return 1;
}

__attribute__((unused))
static int create_user_parent(void)
{
  struct user_trap_frame *frame;
  u64 initial_value = FORK_TEST_INITIAL_VALUE;
  vaddr_t program_start =
      (vaddr_t)fork_test_program_start;
  vaddr_t program_end =
      (vaddr_t)fork_test_program_end;

  if ((program_start & (MINIRV_PAGE_SIZE - 1ULL)) != 0 ||
      program_end <= program_start ||
      program_end - program_start > MINIRV_PAGE_SIZE) {
    return 0;
  }

  fork_test_parent =
      process_allocate((struct process *)0);
  if (fork_test_parent == (struct process *)0 ||
      address_space_map_page(
          fork_test_parent->address_space,
          FORK_TEST_CODE_ADDRESS,
          (paddr_t)program_start,
          VM_PAGE_READ | VM_PAGE_EXECUTE | VM_PAGE_USER,
          0) != MINIRV_OK ||
      address_space_allocate_user(
          fork_test_parent->address_space,
          FORK_TEST_DATA_ADDRESS,
          MINIRV_PAGE_SIZE,
          VM_PAGE_READ | VM_PAGE_WRITE) != MINIRV_OK ||
      address_space_allocate_user(
          fork_test_parent->address_space,
          FORK_TEST_STACK_ADDRESS,
          MINIRV_PAGE_SIZE,
          VM_PAGE_READ | VM_PAGE_WRITE) != MINIRV_OK ||
      copy_to_user(
          fork_test_parent->address_space,
          FORK_TEST_DATA_ADDRESS,
          &initial_value,
          sizeof(initial_value)) != MINIRV_OK) {
    return 0;
  }

  fork_test_parent_io =
      fork_test_io_create_source();
  if (fork_test_parent_io == (struct process_io *)0 ||
      process_adopt_io(
          fork_test_parent,
          fork_test_parent_io,
          process_io_destroy) != MINIRV_OK ||
      trap_prepare_process(
          fork_test_parent,
          FORK_TEST_CODE_ADDRESS,
          FORK_TEST_STACK_TOP) != MINIRV_OK) {
    return 0;
  }

  frame = (struct user_trap_frame *)
      fork_test_parent->user_trap_frame_page;
  if (frame == (struct user_trap_frame *)0) {
    return 0;
  }

  fork_test_parent_pid = fork_test_parent->id;
  scheduler_prepare_process(
      fork_test_parent,
      trap_enter_user_process,
      (void *)0);
  if (configure_failure_case() == 0) {
    return 0;
  }
  process_make_runnable(fork_test_parent);
  return 1;
}

static int initialize_global_test(void)
{
  memory_system_init();
  vm_system_init();
  interrupt_system_init();
  process_system_init();
  scheduler_system_init();
  trap_system_init();
  syscall_system_init();
  trap_user_system_init();
  spinlock_init(&fork_test_lock, "fork-test");
  fork_test_io_reset();

  if (syscall_register(
          FORK_TEST_SYSCALL_FORK,
          fork_handler) != MINIRV_OK ||
      syscall_register(
          FORK_TEST_SYSCALL_WAIT,
          wait_handler) != MINIRV_OK ||
      syscall_register(
          FORK_TEST_SYSCALL_REPORT,
          report_handler) != MINIRV_OK ||
      syscall_register(
          FORK_TEST_SYSCALL_EXIT,
          exit_handler) != MINIRV_OK) {
    return 0;
  }

  fork_test_initial_free_pages = memory_free_pages();
  return 1;
}

__attribute__((unused))
static void locked_fork_entry(void *argument)
{
  (void)argument;
  spinlock_acquire(&fork_test_lock);
  (void)process_fork();
  finish_test(1);
}

static int prepare_test(void)
{
#ifdef MINIRV_FORK_TEST_NO_CURRENT
  return 1;
#elif defined(MINIRV_FORK_TEST_LOCKED)
  fork_test_parent =
      process_allocate((struct process *)0);
  if (fork_test_parent == (struct process *)0) {
    return 0;
  }
  scheduler_prepare_process(
      fork_test_parent,
      locked_fork_entry,
      (void *)0);
  process_make_runnable(fork_test_parent);
  return 1;
#else
  return create_user_parent();
#endif
}

__attribute__((unused))
static i32 first_failure_code(u64 failures)
{
  i32 code = 1;

  while ((failures & 1ULL) == 0) {
    failures >>= 1;
    ++code;
  }

  return code;
}

__attribute__((unused))
static void validate_and_reap(void)
{
#ifdef MINIRV_FORK_EXPECT_ERROR
  if (fork_test_child_reports != 0 ||
      fork_test_parent_reports != 0 ||
      fork_test_error_reports != 1 ||
      fork_test_exit_calls != 1 ||
      fork_test_parent->exit_status != 0x51) {
    record_failure(1ULL << 10);
  }
#else
  if (fork_test_child_reports != 1 ||
      fork_test_parent_reports != 1 ||
      fork_test_error_reports != 0 ||
      fork_test_exit_calls != 2 ||
      fork_test_child_pid <= 0 ||
      fork_test_parent->exit_status != 0x41 ||
      fork_test_io_clone_count() != 1) {
    record_failure(1ULL << 11);
  }
#endif

#ifdef MINIRV_FORK_TEST_TRAP_OOM
  if (fork_test_io_destroy_count() != 2) {
    record_failure(1ULL << 12);
  }
#elif defined(MINIRV_FORK_TEST_IO_FAILURE)
  if (fork_test_io_destroy_count() != 1) {
    record_failure(1ULL << 12);
  }
#else
  if (fork_test_io_destroy_count() != 2) {
    record_failure(1ULL << 12);
  }
#endif

  if (fork_test_io_live_count() != 0 ||
      fork_test_io_error_count() != 0 ||
      process_count_state(PROCESS_ZOMBIE) != 1) {
    record_failure(1ULL << 13);
  }

  release_held_pages();
  process_reap(fork_test_parent);
  if (scheduler_run_once() != 0 ||
      process_count_state(PROCESS_UNUSED) !=
          MINIRV_PROCESS_TABLE_CAPACITY ||
      memory_free_pages() !=
          fork_test_initial_free_pages) {
    record_failure(1ULL << 14);
  }

#ifdef MINIRV_FORK_TEST_FORCE_FAILURE
  record_failure(1ULL << 15);
#endif
}

static void run_fail_stop_case(u32 hart_id)
{
#ifdef MINIRV_FORK_FAIL_STOP_CASE
  if (hart_id != 0) {
    wait_forever();
  }

#ifdef MINIRV_FORK_TEST_NO_CURRENT
  (void)process_fork();
#else
  (void)scheduler_run_once();
#endif
  finish_test(1);
#else
  (void)hart_id;
#endif
}

__attribute__((noreturn))
void kernel_main(u64 hart_id, paddr_t device_tree_address)
{
  if (hart_id >= MINIRV_FORK_TEST_HARTS ||
      device_tree_address == 0) {
    wait_forever();
  }

  sync_cpu_init();
  if (hart_id == 0) {
    if (initialize_global_test() == 0 ||
        prepare_test() == 0) {
      finish_test(1);
    }
    riscv_memory_fence();
    fork_test_ready = 1;
  } else {
    wait_for_counter(&fork_test_ready, 1);
  }

  vm_cpu_init();
  interrupt_cpu_init();
  trap_cpu_init();
  run_fail_stop_case((u32)hart_id);

#ifndef MINIRV_FORK_FAIL_STOP_CASE
  while (process_state_read(fork_test_parent) !=
         PROCESS_ZOMBIE) {
    (void)scheduler_run_once();
  }

  (void)atomic_add(&fork_test_quiescent_harts, 1);
  if (hart_id == 0) {
    wait_for_counter(
        &fork_test_quiescent_harts,
        MINIRV_FORK_TEST_HARTS);
    validate_and_reap();
    finish_test(
        fork_test_failures == 0
            ? 0
            : first_failure_code(
                  fork_test_failures));
  }
#endif

  wait_forever();
}
