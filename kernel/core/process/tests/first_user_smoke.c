#include "../first_user_internal.h"
#include "../exec_internal.h"
#include "../process_internal.h"
#include "exec_vfs_double.h"
#include "first_user_storage_double.h"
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
#include "../../trap/user_trap_internal.h"
#include "../../vm/vm_internal.h"

#ifndef MINIRV_FIRST_USER_TEST_HARTS
#define MINIRV_FIRST_USER_TEST_HARTS 4
#endif

#define FIRST_USER_TEXT_ADDRESS 0x10000ULL
#define FIRST_USER_DATA_ADDRESS 0x12000ULL
#define FIRST_USER_STACK_BASE 0x3fffffd000ULL
#define FIRST_USER_STACK_TOP 0x3fffffe000ULL
#define FIRST_USER_GUARD_BASE 0x3fffffc000ULL
#define FIRST_USER_REPORT_SYSCALL 117U
#define FIRST_USER_TARGET_WRITE 0x5aa55aa55aa55aa5ULL

#define MINIRV_QEMU_TEST_ADDRESS 0x00100000ULL
#define MINIRV_QEMU_TEST_PASS 0x00005555U
#define MINIRV_QEMU_TEST_FAIL_SIGNATURE 0x00003333U

#if defined(MINIRV_FIRST_USER_TEST_DUPLICATE) || \
    defined(MINIRV_FIRST_USER_TEST_LOCKED) || \
    defined(MINIRV_FIRST_USER_TEST_CURRENT) || \
    defined(MINIRV_FIRST_USER_TEST_WRONG_HART)
#define MINIRV_FIRST_USER_FAIL_STOP_CASE
#endif

static volatile u64 first_user_test_ready;
static volatile u64 first_user_test_quiescent_harts;
static volatile u64 first_user_test_failures;
static volatile u64 first_user_test_target_reports;
static volatile u64 first_user_test_failure_reports;
static struct process *first_user_test_process;
static struct address_space *first_user_test_initial_space;
static u64 first_user_test_initial_free_pages;
static volatile u64 first_user_test_resident_free_pages;
static void *first_user_test_held_pages;
static struct spinlock first_user_test_lock;

static u64 atomic_add(volatile u64 *address, i64 value)
{
  u64 previous;

  __asm__ volatile(
      "amoadd.d %0, %2, (%1)"
      : "=r"(previous)
      : "r"(address), "r"((u64)value)
      : "memory");
  return previous;
}

static void record_failure(u64 failure_mask)
{
  __asm__ volatile(
      "amoor.d zero, %1, (%0)"
      :
      : "r"(&first_user_test_failures), "r"(failure_mask)
      : "memory");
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
    result = ((u32)failed << 16) |
             MINIRV_QEMU_TEST_FAIL_SIGNATURE;
  }
  vm_cpu_disable();
  riscv_memory_fence();
  *test_device = result;
  riscv_memory_fence();
  wait_forever();
}

static void release_held_pages(void)
{
  while (first_user_test_held_pages != (void *)0) {
    void *page = first_user_test_held_pages;

    first_user_test_held_pages = *(void **)page;
    page_free(page);
  }
}

static int hold_pages_until(u64 target_free_pages)
{
  while (memory_free_pages() > target_free_pages) {
    void *page = page_alloc();

    if (page == (void *)0) {
      return 0;
    }
    *(void **)page = first_user_test_held_pages;
    first_user_test_held_pages = page;
  }
  return memory_free_pages() == target_free_pages;
}

static int vfs_is_balanced(void)
{
  return exec_test_vfs_live_count() == 0 &&
         exec_test_vfs_open_count() ==
             exec_test_vfs_close_count() &&
         exec_test_vfs_error_count() == 0;
}

static int validate_bootstrap_rollback(
    u64 expected_free_pages)
{
  return process_current() == first_user_test_process &&
         process_current_id() == 1 &&
         process_current_address_space() ==
             first_user_test_initial_space &&
         process_current_io() == (struct process_io *)0 &&
         memory_free_pages() == expected_free_pages &&
         fork_test_io_live_count() == 0 &&
         vfs_is_balanced() != 0;
}

static int validate_target_image(i32 argument_count,
                                 vaddr_t argument_vector,
                                 vaddr_t stack_pointer)
{
  struct address_space *space =
      process_current_address_space();
  paddr_t physical_address;
  u64 permissions;
  u64 data_value = 0;
  u64 bss_value = 1;
  u64 written_value = 0;
  vaddr_t first_argument = 0;
  vaddr_t terminator = 1;
  char first_string[8];

  if (process_current_id() != 1 ||
      process_current() == (struct process *)0 ||
      process_current_io() == (struct process_io *)0 ||
      fork_test_io_live_count() != 1 ||
      argument_count != 1 ||
      argument_vector != stack_pointer ||
      argument_vector < FIRST_USER_STACK_BASE ||
      argument_vector >= FIRST_USER_STACK_TOP ||
      (stack_pointer & 0xFULL) != 0 ||
      vfs_is_balanced() == 0) {
    return -1;
  }

  if (address_space_query(
          space, FIRST_USER_TEXT_ADDRESS,
          &physical_address, &permissions) != MINIRV_OK ||
      permissions !=
          (VM_PAGE_READ | VM_PAGE_EXECUTE | VM_PAGE_USER) ||
      address_space_query(
          space, FIRST_USER_DATA_ADDRESS,
          &physical_address, &permissions) != MINIRV_OK ||
      permissions !=
          (VM_PAGE_READ | VM_PAGE_WRITE | VM_PAGE_USER) ||
      address_space_query(
          space, FIRST_USER_STACK_BASE,
          &physical_address, &permissions) != MINIRV_OK ||
      permissions !=
          (VM_PAGE_READ | VM_PAGE_WRITE | VM_PAGE_USER) ||
      address_space_query(
          space, FIRST_USER_GUARD_BASE,
          &physical_address, &permissions) != MINIRV_ENOENT ||
      address_space_query(
          space, 0,
          &physical_address, &permissions) != MINIRV_ENOENT) {
    return -2;
  }

  if (copy_from_user(
          space, &data_value, FIRST_USER_DATA_ADDRESS,
          sizeof(data_value)) != MINIRV_OK ||
      data_value != 0x1122334455667788ULL) {
    return -3;
  }
  if (copy_from_user(
          space, &bss_value, FIRST_USER_DATA_ADDRESS + 16ULL,
          sizeof(bss_value)) != MINIRV_OK ||
      bss_value != 0) {
    return -4;
  }
  if (copy_from_user(
          space, &written_value,
          FIRST_USER_DATA_ADDRESS + 32ULL,
          sizeof(written_value)) != MINIRV_OK ||
      written_value != FIRST_USER_TARGET_WRITE) {
    return -5;
  }
  if (copy_from_user(
          space, &first_argument, argument_vector,
          sizeof(first_argument)) != MINIRV_OK ||
      copy_from_user(
          space, &terminator,
          argument_vector + sizeof(vaddr_t),
          sizeof(terminator)) != MINIRV_OK ||
      terminator != 0) {
    return -6;
  }
  if (copy_string_from_user(
          space, first_string, first_argument,
          5) != MINIRV_OK ||
      first_string[0] != 'i' ||
      first_string[1] != 'n' ||
      first_string[2] != 'i' ||
      first_string[3] != 't' ||
      first_string[4] != '\0') {
    return -7;
  }
  return 0;
}

static i64 report_handler(void)
{
  i32 role;
  i32 argument_count;
  vaddr_t argument_vector;
  vaddr_t stack_pointer;
  int validation;

  if (syscall_get_i32(0, &role) != MINIRV_OK ||
      syscall_get_i32(1, &argument_count) != MINIRV_OK ||
      syscall_get_address(2, &argument_vector) != MINIRV_OK ||
      syscall_get_address(3, &stack_pointer) != MINIRV_OK) {
    record_failure(1ULL << 0);
    return MINIRV_EFAULT;
  }

  if (role == 1) {
    validation = validate_target_image(
        argument_count, argument_vector,
        stack_pointer);
    if (validation < 0) {
      record_failure(1ULL << (u32)(-validation));
    }
    first_user_test_process = process_current();
    first_user_test_resident_free_pages =
        memory_free_pages();
    riscv_memory_fence();
    (void)atomic_add(&first_user_test_target_reports, 1);
#ifdef MINIRV_FIRST_USER_TEST_ROLLBACK
    process_exit(0x41);
#endif
  } else {
    record_failure(1ULL << 10);
    (void)atomic_add(&first_user_test_failure_reports, 1);
  }
  return MINIRV_OK;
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
  spinlock_init(&first_user_test_lock, "first-user-test");
  exec_test_vfs_reset();
  fork_test_io_reset();
  first_user_test_storage_reset();

  if (process_syscalls_register() != MINIRV_OK ||
      syscall_register(
          FIRST_USER_REPORT_SYSCALL,
          report_handler) != MINIRV_OK) {
    return 0;
  }
  first_user_test_initial_free_pages = memory_free_pages();
  return 1;
}

__attribute__((noreturn, unused))
static void rollback_entry(void *argument)
{
  u64 free_pages = memory_free_pages();
  i32 result;

  if (argument != (void *)0 ||
      process_current() != first_user_test_process ||
      process_current_id() != 1) {
    finish_test(1);
  }

  first_user_test_initial_space =
      process_current_address_space();

  first_user_test_storage_fail_next_late();
  result = process_prepare_first_user_current();
  if (result != MINIRV_EIO ||
      validate_bootstrap_rollback(free_pages) == 0 ||
      fork_test_io_create_count() != 0) {
    record_failure(1ULL << 3);
  }

  fork_test_io_fail_next_create();
  result = process_prepare_first_user_current();
  if (result != MINIRV_ENOMEM ||
      validate_bootstrap_rollback(free_pages) == 0 ||
      fork_test_io_create_count() != 1) {
    record_failure(1ULL << 4);
  }

  exec_test_vfs_fail_next_read();
  result = process_prepare_first_user_current();
  if (result != MINIRV_EIO ||
      validate_bootstrap_rollback(free_pages) == 0 ||
      fork_test_io_destroy_count() != 1) {
    record_failure(1ULL << 5);
  }

  if (hold_pages_until(2) == 0) {
    finish_test(1);
  }
  result = process_prepare_first_user_current();
  if (result != MINIRV_ENOMEM ||
      validate_bootstrap_rollback(2) == 0 ||
      fork_test_io_destroy_count() != 2) {
    record_failure(1ULL << 6);
  }
  release_held_pages();
  if (validate_bootstrap_rollback(free_pages) == 0) {
    record_failure(1ULL << 7);
  }

  if (process_prepare_first_user_current() != MINIRV_OK) {
    finish_test(1);
  }
  trap_enter_user_process((void *)0);
}

__attribute__((noreturn, unused))
static void current_context_entry(void *argument)
{
  (void)argument;
  process_create_first_user();
  finish_test(1);
}

static int prepare_test(void)
{
#ifdef MINIRV_FIRST_USER_TEST_ROLLBACK
  first_user_test_process =
      process_allocate((struct process *)0);
  if (first_user_test_process == (struct process *)0 ||
      first_user_test_process->id != 1) {
    return 0;
  }
  scheduler_prepare_process(
      first_user_test_process, rollback_entry, (void *)0);
  process_make_runnable(first_user_test_process);
#elif defined(MINIRV_FIRST_USER_TEST_CURRENT)
  first_user_test_process =
      process_allocate((struct process *)0);
  if (first_user_test_process == (struct process *)0) {
    return 0;
  }
  scheduler_prepare_process(
      first_user_test_process,
      current_context_entry,
      (void *)0);
  process_make_runnable(first_user_test_process);
#elif defined(MINIRV_FIRST_USER_TEST_WRONG_HART)
  return 1;
#else
  process_create_first_user();
#ifdef MINIRV_FIRST_USER_TEST_DUPLICATE
  process_create_first_user();
#endif
#ifdef MINIRV_FIRST_USER_TEST_LOCKED
  finish_test(1);
#endif
#endif
  return 1;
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
static void validate_completion(void)
{
#ifdef MINIRV_FIRST_USER_TEST_ROLLBACK
  const u64 expected_late_calls = 5;
  const u64 expected_io_creates = 4;
  const u64 expected_io_destroys = 3;
  const u64 expected_io_live = 0;
  const u64 expected_vfs_opens = 3;
#else
  const u64 expected_late_calls = 1;
  const u64 expected_io_creates = 1;
  const u64 expected_io_destroys = 0;
  const u64 expected_io_live = 1;
  const u64 expected_vfs_opens = 1;
#endif

  if (first_user_test_process == (struct process *)0 ||
      first_user_test_target_reports != 1 ||
      first_user_test_failure_reports != 0 ||
      first_user_test_process->id != 1 ||
      first_user_test_process->parent_id != 0 ||
      first_user_test_storage_late_count() !=
          expected_late_calls ||
      fork_test_io_create_count() != expected_io_creates ||
      fork_test_io_clone_count() != 0 ||
      fork_test_io_destroy_count() != expected_io_destroys ||
      fork_test_io_live_count() != expected_io_live ||
      fork_test_io_error_count() != 0 ||
      exec_test_vfs_open_count() != expected_vfs_opens ||
      vfs_is_balanced() == 0) {
    record_failure(1ULL << 8);
  }

#ifdef MINIRV_FIRST_USER_TEST_ROLLBACK
  if (first_user_test_process->exit_status != 0x41 ||
      fork_test_io_live_count() != 0) {
    record_failure(1ULL << 9);
  }
  process_reap(first_user_test_process);
  if (scheduler_run_once() != 0 ||
      process_count_state(PROCESS_UNUSED) !=
          MINIRV_PROCESS_TABLE_CAPACITY ||
      memory_free_pages() !=
          first_user_test_initial_free_pages) {
    record_failure(1ULL << 9);
  }
#else
  if (process_state_read(first_user_test_process) !=
          PROCESS_RUNNABLE ||
      process_current_io() != (struct process_io *)0 ||
      first_user_test_process->io ==
          (struct process_io *)0 ||
      fork_test_io_live_count() != 1 ||
      process_count_state(PROCESS_UNUSED) !=
          MINIRV_PROCESS_TABLE_CAPACITY - 1U ||
      first_user_test_resident_free_pages == 0 ||
      first_user_test_resident_free_pages >=
          first_user_test_initial_free_pages ||
      memory_free_pages() !=
          first_user_test_resident_free_pages) {
    record_failure(1ULL << 9);
  }
#endif
#ifdef MINIRV_FIRST_USER_TEST_FORCE_FAILURE
  record_failure(1ULL << 10);
#endif
}

static void run_fail_stop_case(u32 hart_id)
{
#ifdef MINIRV_FIRST_USER_FAIL_STOP_CASE
#ifdef MINIRV_FIRST_USER_TEST_WRONG_HART
  if (hart_id == 1) {
    process_create_first_user();
    finish_test(1);
  }
  wait_forever();
#elif defined(MINIRV_FIRST_USER_TEST_CURRENT)
  if (hart_id == 0) {
    (void)scheduler_run_once();
    finish_test(1);
  }
  wait_forever();
#else
  (void)hart_id;
  finish_test(1);
#endif
#else
  (void)hart_id;
#endif
}

__attribute__((noreturn))
void kernel_main(u64 hart_id, paddr_t device_tree_address)
{
  if (hart_id >= MINIRV_FIRST_USER_TEST_HARTS ||
      device_tree_address == 0) {
    wait_forever();
  }

  sync_cpu_init();
  if (hart_id == 0) {
    if (initialize_global_test() == 0) {
      finish_test(1);
    }
#ifdef MINIRV_FIRST_USER_TEST_LOCKED
    spinlock_acquire(&first_user_test_lock);
#endif
    if (prepare_test() == 0) {
      finish_test(1);
    }
    riscv_memory_fence();
    first_user_test_ready = 1;
  } else {
    wait_for_counter(&first_user_test_ready, 1);
  }

  vm_cpu_init();
  interrupt_cpu_init();
  trap_cpu_init();
  run_fail_stop_case((u32)hart_id);

#ifndef MINIRV_FIRST_USER_FAIL_STOP_CASE
#ifdef MINIRV_FIRST_USER_TEST_ROLLBACK
  while (first_user_test_process == (struct process *)0 ||
         process_state_read(first_user_test_process) !=
             PROCESS_ZOMBIE) {
    (void)scheduler_run_once();
  }
#else
  while (first_user_test_target_reports == 0 &&
         first_user_test_failure_reports == 0) {
    (void)scheduler_run_once();
  }
#endif

  (void)atomic_add(&first_user_test_quiescent_harts, 1);
  if (hart_id == 0) {
    wait_for_counter(
        &first_user_test_quiescent_harts,
        MINIRV_FIRST_USER_TEST_HARTS);
    validate_completion();
    finish_test(
        first_user_test_failures == 0
            ? 0
            : first_failure_code(
                  first_user_test_failures));
  }
#endif
  wait_forever();
}
