#include "../exec_internal.h"
#include "../process_internal.h"
#include "exec_vfs_double.h"
#include "fork_process_io_double.h"
#include "../../../include/api/core/memory.h"
#include "../../../include/api/core/process.h"
#include "../../../include/api/core/scheduler.h"
#include "../../../include/api/core/syscall.h"
#include "../../../include/api/core/trap.h"
#include "../../../include/api/core/usercopy.h"
#include "../../../include/api/io/process_io.h"
#include "../../../include/base/constants.h"
#include "../../../include/base/error.h"
#include "../../arch/riscv/csr.h"
#include "../../interrupt/interrupt_internal.h"
#include "../../scheduler/scheduler_internal.h"
#include "../../sync/sync_internal.h"
#include "../../trap/user_trap_internal.h"
#include "../../vm/vm_internal.h"

#ifndef MINIRV_EXEC_TEST_HARTS
#define MINIRV_EXEC_TEST_HARTS 4
#endif

#define EXEC_TEST_BOOT_ADDRESS 0x4000ULL
#define EXEC_TEST_DATA_ADDRESS 0x6000ULL
#define EXEC_TEST_INITIAL_STACK 0x8000ULL
#define EXEC_TEST_INITIAL_STACK_TOP \
  (EXEC_TEST_INITIAL_STACK + MINIRV_PAGE_SIZE)
#define EXEC_TEST_TEXT_ADDRESS 0x10000ULL
#define EXEC_TEST_TARGET_DATA 0x12000ULL
#define EXEC_TEST_STACK_BASE 0x3fffffd000ULL
#define EXEC_TEST_STACK_TOP 0x3fffffe000ULL
#define EXEC_TEST_GUARD_BASE 0x3fffffc000ULL

#define EXEC_PATH_BAD_MAGIC_OFFSET 0U
#define EXEC_PATH_TRUNCATED_OFFSET 32U
#define EXEC_PATH_OVERLAP_OFFSET 64U
#define EXEC_PATH_ZERO_PAGE_OFFSET 96U
#define EXEC_PATH_BAD_MACHINE_OFFSET 128U
#define EXEC_PATH_BAD_ENTRY_OFFSET 160U
#define EXEC_PATH_IO_ERROR_OFFSET 192U
#define EXEC_PATH_RELATIVE_OFFSET 224U
#define EXEC_PATH_GOOD_OFFSET 256U
#define EXEC_ARGUMENT_ZERO_OFFSET 288U
#define EXEC_ARGUMENT_ONE_OFFSET 320U
#define EXEC_ARGUMENT_TWO_OFFSET 352U
#define EXEC_ARGUMENT_VECTOR_OFFSET 384U
#define EXEC_TOO_MANY_VECTOR_OFFSET 448U
#define EXEC_MODE_OFFSET 640U
#define EXEC_SENTINEL_OFFSET 704U

#define EXEC_TEST_REPORT_SYSCALL 116U
#define EXEC_TEST_SENTINEL 0xa1b2c3d4e5f60718ULL
#define EXEC_TEST_TARGET_WRITE 0x55aa55aa55aa55aaULL

#define MINIRV_QEMU_TEST_ADDRESS 0x00100000ULL
#define MINIRV_QEMU_TEST_PASS 0x00005555U
#define MINIRV_QEMU_TEST_FAIL_SIGNATURE 0x00003333U

#if defined(MINIRV_EXEC_TEST_NO_CURRENT) || \
    defined(MINIRV_EXEC_TEST_LOCKED)
#define MINIRV_EXEC_FAIL_STOP_CASE
#endif

extern void exec_test_boot_program_start(void);
extern void exec_test_boot_program_end(void);

static volatile u64 exec_test_ready;
static volatile u64 exec_test_quiescent_harts;
static volatile u64 exec_test_failures;
static volatile u64 exec_test_old_reports;
static volatile u64 exec_test_target_reports;
static volatile u64 exec_test_failure_reports;
static volatile u32 exec_test_expected_stage;
static struct process *exec_test_process;
static struct address_space *exec_test_old_space;
static struct process_io *exec_test_io;
static u64 exec_test_initial_free_pages;
static u64 exec_test_free_before_call;
static void *exec_test_held_pages;
static struct spinlock exec_test_lock;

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
  (void)atomic_or(&exec_test_failures, failure_mask);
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

static void write_string(u8 *page,
                         usize offset,
                         const char *string)
{
  usize index = 0;

  do {
    page[offset + index] = (u8)string[index];
  } while (string[index++] != '\0');
}

static void clear_page(void *page)
{
  u64 *words = (u64 *)page;
  usize index;

  for (index = 0;
       index < MINIRV_PAGE_SIZE / sizeof(u64);
       ++index) {
    words[index] = 0;
  }
}

static void populate_boot_data(void *page)
{
  u8 *bytes = (u8 *)page;
  vaddr_t *arguments;
  vaddr_t *too_many;
  u32 index;

  clear_page(page);
  write_string(bytes, EXEC_PATH_BAD_MAGIC_OFFSET,
               "/exec-bad-magic");
  write_string(bytes, EXEC_PATH_TRUNCATED_OFFSET,
               "/exec-truncated");
  write_string(bytes, EXEC_PATH_OVERLAP_OFFSET,
               "/exec-overlap");
  write_string(bytes, EXEC_PATH_ZERO_PAGE_OFFSET,
               "/exec-zero-page");
  write_string(bytes, EXEC_PATH_BAD_MACHINE_OFFSET,
               "/exec-bad-machine");
  write_string(bytes, EXEC_PATH_BAD_ENTRY_OFFSET,
               "/exec-bad-entry");
  write_string(bytes, EXEC_PATH_IO_ERROR_OFFSET,
               "/exec-io-error");
  write_string(bytes, EXEC_PATH_RELATIVE_OFFSET,
               "exec-good");
  write_string(bytes, EXEC_PATH_GOOD_OFFSET,
               "/exec-good");
  write_string(bytes, EXEC_ARGUMENT_ZERO_OFFSET,
               "exec-good");
  write_string(bytes, EXEC_ARGUMENT_ONE_OFFSET,
               "alpha");
  write_string(bytes, EXEC_ARGUMENT_TWO_OFFSET,
               "beta");

  arguments = (vaddr_t *)(bytes +
                          EXEC_ARGUMENT_VECTOR_OFFSET);
  arguments[0] = EXEC_TEST_DATA_ADDRESS +
                 EXEC_ARGUMENT_ZERO_OFFSET;
  arguments[1] = EXEC_TEST_DATA_ADDRESS +
                 EXEC_ARGUMENT_ONE_OFFSET;
  arguments[2] = EXEC_TEST_DATA_ADDRESS +
                 EXEC_ARGUMENT_TWO_OFFSET;
  arguments[3] = 0;

  too_many = (vaddr_t *)(bytes +
                         EXEC_TOO_MANY_VECTOR_OFFSET);
  for (index = 0; index <= 16U; ++index) {
    too_many[index] = EXEC_TEST_DATA_ADDRESS +
                      EXEC_ARGUMENT_ONE_OFFSET;
  }

#ifdef MINIRV_EXEC_TEST_OOM
  *(u64 *)(bytes + EXEC_MODE_OFFSET) = 1;
#else
  *(u64 *)(bytes + EXEC_MODE_OFFSET) = 0;
#endif
  *(u64 *)(bytes + EXEC_SENTINEL_OFFSET) =
      EXEC_TEST_SENTINEL;
}

static void release_held_pages(void)
{
  while (exec_test_held_pages != (void *)0) {
    void *page = exec_test_held_pages;

    exec_test_held_pages = *(void **)page;
    page_free(page);
  }
}

__attribute__((unused))
static int hold_pages_until(u64 target_free_pages)
{
  while (memory_free_pages() > target_free_pages) {
    void *page = page_alloc();

    if (page == (void *)0) {
      return 0;
    }
    *(void **)page = exec_test_held_pages;
    exec_test_held_pages = page;
  }

  return memory_free_pages() == target_free_pages;
}

static int validate_vfs_closed(void)
{
  return exec_test_vfs_live_count() == 0 &&
         exec_test_vfs_open_count() ==
             exec_test_vfs_close_count() &&
         exec_test_vfs_error_count() == 0;
}

static int validate_old_image(u32 stage)
{
  struct address_space *space =
      process_current_address_space();
  u64 sentinel = 0;

  return stage == exec_test_expected_stage &&
         process_current() == exec_test_process &&
         space == exec_test_old_space &&
         process_current_io() == exec_test_io &&
         copy_from_user(
             space,
             &sentinel,
             EXEC_TEST_DATA_ADDRESS +
                 EXEC_SENTINEL_OFFSET,
             sizeof(sentinel)) == MINIRV_OK &&
         sentinel == EXEC_TEST_SENTINEL &&
         memory_free_pages() ==
             exec_test_free_before_call &&
         validate_vfs_closed() != 0;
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
  char first_string[16];

  if (space == (struct address_space *)0 ||
      space == exec_test_old_space ||
      process_current_io() != exec_test_io ||
      argument_count != 3 ||
      argument_vector != stack_pointer ||
      argument_vector < EXEC_TEST_STACK_BASE ||
      argument_vector >= EXEC_TEST_STACK_TOP ||
      (stack_pointer & 0xFULL) != 0 ||
      exec_test_expected_stage != 12U ||
      validate_vfs_closed() == 0) {
    return 0;
  }

  if (address_space_query(
          space,
          EXEC_TEST_TEXT_ADDRESS,
          &physical_address,
          &permissions) != MINIRV_OK ||
      permissions !=
          (VM_PAGE_READ | VM_PAGE_EXECUTE |
           VM_PAGE_USER) ||
      address_space_query(
          space,
          EXEC_TEST_TARGET_DATA,
          &physical_address,
          &permissions) != MINIRV_OK ||
      permissions !=
          (VM_PAGE_READ | VM_PAGE_WRITE |
           VM_PAGE_USER) ||
      address_space_query(
          space,
          EXEC_TEST_STACK_BASE,
          &physical_address,
          &permissions) != MINIRV_OK ||
      permissions !=
          (VM_PAGE_READ | VM_PAGE_WRITE |
           VM_PAGE_USER) ||
      address_space_query(
          space,
          EXEC_TEST_GUARD_BASE,
          &physical_address,
          &permissions) != MINIRV_ENOENT ||
      address_space_query(
          space,
          0,
          &physical_address,
          &permissions) != MINIRV_ENOENT) {
    return 0;
  }

  if (copy_from_user(
          space,
          &data_value,
          EXEC_TEST_TARGET_DATA,
          sizeof(data_value)) != MINIRV_OK ||
      data_value != 0x1122334455667788ULL ||
      copy_from_user(
          space,
          &bss_value,
          EXEC_TEST_TARGET_DATA + 16ULL,
          sizeof(bss_value)) != MINIRV_OK ||
      bss_value != 0 ||
      copy_from_user(
          space,
          &written_value,
          EXEC_TEST_TARGET_DATA + 32ULL,
          sizeof(written_value)) != MINIRV_OK ||
      written_value != EXEC_TEST_TARGET_WRITE ||
      copy_from_user(
          space,
          &first_argument,
          argument_vector,
          sizeof(first_argument)) != MINIRV_OK ||
      copy_string_from_user(
          space,
          first_string,
          first_argument,
          sizeof(first_string)) != MINIRV_OK ||
      first_string[0] != 'e' ||
      first_string[9] != '\0') {
    return 0;
  }

  return 1;
}

static i64 report_handler(void)
{
  i32 role;
  i32 value;
  vaddr_t first_address;
  vaddr_t second_address;

  if (syscall_get_i32(0, &role) != MINIRV_OK ||
      syscall_get_i32(1, &value) != MINIRV_OK ||
      syscall_get_address(2, &first_address) !=
          MINIRV_OK ||
      syscall_get_address(3, &second_address) !=
          MINIRV_OK) {
    record_failure(1ULL << 0);
    return MINIRV_EFAULT;
  }

  if (role == 0) {
    if (validate_old_image((u32)value) == 0) {
      record_failure(1ULL << 1);
    }
    ++exec_test_expected_stage;
    (void)atomic_add(&exec_test_old_reports, 1);

#ifdef MINIRV_EXEC_TEST_OOM
    if (value == 1) {
      release_held_pages();
      exec_test_free_before_call =
          memory_free_pages();
    }
#endif
  } else if (role == 1) {
    if (validate_target_image(
            value,
            first_address,
            second_address) == 0) {
      record_failure(1ULL << 2);
    }
    (void)atomic_add(&exec_test_target_reports, 1);
  } else {
    record_failure(1ULL << 3);
    (void)atomic_add(&exec_test_failure_reports, 1);
  }

  return MINIRV_OK;
}

__attribute__((unused))
static int prepare_user_process(void)
{
  vaddr_t boot_start =
      (vaddr_t)exec_test_boot_program_start;
  vaddr_t boot_end =
      (vaddr_t)exec_test_boot_program_end;
  paddr_t data_page;
  u64 permissions;

  if ((boot_start & (MINIRV_PAGE_SIZE - 1ULL)) != 0 ||
      boot_end <= boot_start ||
      boot_end - boot_start > MINIRV_PAGE_SIZE) {
    return 0;
  }

  exec_test_process =
      process_allocate((struct process *)0);
  if (exec_test_process == (struct process *)0 ||
      address_space_map_page(
          exec_test_process->address_space,
          EXEC_TEST_BOOT_ADDRESS,
          (paddr_t)boot_start,
          VM_PAGE_READ | VM_PAGE_EXECUTE | VM_PAGE_USER,
          0) != MINIRV_OK ||
      address_space_allocate_user(
          exec_test_process->address_space,
          EXEC_TEST_DATA_ADDRESS,
          MINIRV_PAGE_SIZE,
          VM_PAGE_READ | VM_PAGE_WRITE) != MINIRV_OK ||
      address_space_allocate_user(
          exec_test_process->address_space,
          EXEC_TEST_INITIAL_STACK,
          MINIRV_PAGE_SIZE,
          VM_PAGE_READ | VM_PAGE_WRITE) != MINIRV_OK ||
      address_space_query(
          exec_test_process->address_space,
          EXEC_TEST_DATA_ADDRESS,
          &data_page,
          &permissions) != MINIRV_OK) {
    return 0;
  }
  populate_boot_data((void *)(vaddr_t)data_page);

  exec_test_io = fork_test_io_create_source();
  if (exec_test_io == (struct process_io *)0 ||
      process_adopt_io(
          exec_test_process,
          exec_test_io,
          process_io_destroy) != MINIRV_OK ||
      trap_prepare_process(
          exec_test_process,
          EXEC_TEST_BOOT_ADDRESS,
          EXEC_TEST_INITIAL_STACK_TOP) != MINIRV_OK) {
    return 0;
  }

  exec_test_old_space = exec_test_process->address_space;
  scheduler_prepare_process(
      exec_test_process,
      trap_enter_user_process,
      (void *)0);

#ifdef MINIRV_EXEC_TEST_OOM
  if (hold_pages_until(5) == 0) {
    return 0;
  }
  exec_test_expected_stage = 1;
#else
  exec_test_expected_stage = 2;
#endif
  exec_test_free_before_call = memory_free_pages();
  process_make_runnable(exec_test_process);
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
  spinlock_init(&exec_test_lock, "exec-test");
  exec_test_vfs_reset();
  fork_test_io_reset();

  if (process_syscalls_register() != MINIRV_OK ||
      syscall_register(
          EXEC_TEST_REPORT_SYSCALL,
          report_handler) != MINIRV_OK) {
    return 0;
  }

  exec_test_initial_free_pages = memory_free_pages();
  return 1;
}

__attribute__((unused))
static void locked_exec_entry(void *argument)
{
  (void)argument;
  spinlock_acquire(&exec_test_lock);
  (void)process_exec_syscall();
  finish_test(1);
}

static int prepare_test(void)
{
#ifdef MINIRV_EXEC_TEST_NO_CURRENT
  return 1;
#elif defined(MINIRV_EXEC_TEST_LOCKED)
  exec_test_process =
      process_allocate((struct process *)0);
  if (exec_test_process == (struct process *)0) {
    return 0;
  }
  scheduler_prepare_process(
      exec_test_process,
      locked_exec_entry,
      (void *)0);
  process_make_runnable(exec_test_process);
  return 1;
#else
  return prepare_user_process();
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
#ifdef MINIRV_EXEC_TEST_OOM
  const u64 expected_old_reports = 11;
#else
  const u64 expected_old_reports = 10;
#endif

  if (exec_test_old_reports != expected_old_reports ||
      exec_test_target_reports != 1 ||
      exec_test_failure_reports != 0 ||
      exec_test_expected_stage != 12U ||
      exec_test_process->exit_status != 0x66 ||
      fork_test_io_clone_count() != 0 ||
      fork_test_io_destroy_count() != 1 ||
      fork_test_io_live_count() != 0 ||
      fork_test_io_error_count() != 0 ||
      validate_vfs_closed() == 0) {
    record_failure(1ULL << 4);
  }

  release_held_pages();
  process_reap(exec_test_process);
  if (scheduler_run_once() != 0 ||
      process_count_state(PROCESS_UNUSED) !=
          MINIRV_PROCESS_TABLE_CAPACITY ||
      memory_free_pages() !=
          exec_test_initial_free_pages) {
    record_failure(1ULL << 5);
  }

#ifdef MINIRV_EXEC_TEST_FORCE_FAILURE
  record_failure(1ULL << 6);
#endif
}

static void run_fail_stop_case(u32 hart_id)
{
#ifdef MINIRV_EXEC_FAIL_STOP_CASE
  if (hart_id != 0) {
    wait_forever();
  }

#ifdef MINIRV_EXEC_TEST_NO_CURRENT
  (void)process_exec_syscall();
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
  if (hart_id >= MINIRV_EXEC_TEST_HARTS ||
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
    exec_test_ready = 1;
  } else {
    wait_for_counter(&exec_test_ready, 1);
  }

  vm_cpu_init();
  interrupt_cpu_init();
  trap_cpu_init();
  run_fail_stop_case((u32)hart_id);

#ifndef MINIRV_EXEC_FAIL_STOP_CASE
  while (process_state_read(exec_test_process) !=
         PROCESS_ZOMBIE) {
    (void)scheduler_run_once();
  }

  (void)atomic_add(&exec_test_quiescent_harts, 1);
  if (hart_id == 0) {
    wait_for_counter(
        &exec_test_quiescent_harts,
        MINIRV_EXEC_TEST_HARTS);
    validate_and_reap();
    finish_test(
        exec_test_failures == 0
            ? 0
            : first_failure_code(
                  exec_test_failures));
  }
#endif

  wait_forever();
}
