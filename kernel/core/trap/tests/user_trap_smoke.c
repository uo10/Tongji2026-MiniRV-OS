#include "../trap_frame.h"
#include "../trap_internal.h"
#include "../user_trap_internal.h"
#include "../../../include/api/core/memory.h"
#include "../../../include/api/core/process.h"
#include "../../../include/api/core/scheduler.h"
#include "../../../include/api/core/syscall.h"
#include "../../../include/api/core/trap.h"
#include "../../../include/base/constants.h"
#include "../../../include/base/error.h"
#include "../../arch/riscv/csr.h"
#include "../../interrupt/interrupt_internal.h"
#include "../../process/process_internal.h"
#include "../../scheduler/scheduler_internal.h"
#include "../../sync/sync_internal.h"
#include "../../vm/vm_internal.h"

#ifndef MINIRV_USER_TRAP_TEST_HARTS
#define MINIRV_USER_TRAP_TEST_HARTS 4
#endif

#define USER_TRAP_SYSCALL_YIELD 120U
#define USER_TRAP_SYSCALL_SUM 121U
#define USER_TRAP_SYSCALL_EXIT 122U
#define USER_TRAP_TEST_WORKERS 8U
#define USER_TRAP_TEST_YIELDS 8U
#define USER_TRAP_CODE_ADDRESS 0x1000ULL
#define USER_TRAP_STACK_ADDRESS 0x8000ULL
#define USER_TRAP_STACK_TOP \
  (USER_TRAP_STACK_ADDRESS + MINIRV_PAGE_SIZE)
#define MINIRV_QEMU_TEST_ADDRESS 0x00100000ULL
#define MINIRV_QEMU_TEST_PASS 0x00005555U
#define MINIRV_QEMU_TEST_FAIL_SIGNATURE 0x00003333U

#if defined(MINIRV_USER_TRAP_TEST_NO_CURRENT) || \
    defined(MINIRV_USER_TRAP_TEST_UNPREPARED) || \
    defined(MINIRV_USER_TRAP_TEST_INVALID_RETURN) || \
    defined(MINIRV_USER_TRAP_TEST_ILLEGAL_INSTRUCTION)
#define MINIRV_USER_TRAP_FAIL_STOP_CASE
#endif

extern u8 user_trap_program_start[];
extern u8 user_trap_program_end[];
extern u8 user_trap_illegal_program[];

struct user_trap_test_record {
  struct process *process;
  volatile u64 yield_count;
  volatile u64 hart_mask;
  u32 index;
};

static volatile u64 user_trap_test_ready;
static volatile u64 user_trap_test_failures;
static volatile u64 user_trap_test_migration_stage;
#ifndef MINIRV_USER_TRAP_FAIL_STOP_CASE
static volatile u64 user_trap_test_migration_allow;
static volatile u64 user_trap_test_migration_done;
static volatile u64 user_trap_test_work_start;
static volatile u64 user_trap_test_first_dispatches;
static volatile u64 user_trap_test_continue;
static volatile u64 user_trap_test_quiescent_harts;
#endif
static volatile u64 user_trap_test_sum_calls;
static volatile u64 user_trap_test_exit_calls;
static u64 user_trap_test_initial_free_pages;
static struct user_trap_test_record
    user_trap_test_records[USER_TRAP_TEST_WORKERS + 1U];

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
  (void)atomic_or(&user_trap_test_failures,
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

#ifndef MINIRV_USER_TRAP_FAIL_STOP_CASE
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
static void finish_test(i32 failed)
{
  volatile u32 *test_device =
      (volatile u32 *)(vaddr_t)MINIRV_QEMU_TEST_ADDRESS;
  u32 result = MINIRV_QEMU_TEST_PASS;

  if (failed > 0) {
    result = ((u32)failed << 16) |
             MINIRV_QEMU_TEST_FAIL_SIGNATURE;
  }

  (void)riscv_interrupt_disable();
  riscv_clear_sie(RISCV_SIE_SSIE | RISCV_SIE_SEIE);
  vm_cpu_disable();
  riscv_memory_fence();
  *test_device = result;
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

static i64 user_trap_sum_handler(void)
{
  i64 sum = 0;
  i32 argument;
  i32 index;

  for (index = 0; index < 6; ++index) {
    if (syscall_get_i32(index, &argument) !=
        MINIRV_OK) {
      record_failure(1ULL << 0);
      return MINIRV_EINVAL;
    }
    sum += argument;
  }

  (void)atomic_add(&user_trap_test_sum_calls, 1);
  return sum;
}

static i64 user_trap_yield_handler(void)
{
  struct process *current = process_current();
  struct user_trap_test_record *record;
  i32 index;
  i32 round;
  i32 resumed_index;
  i32 resumed_round;
  u32 hart_id = (u32)riscv_read_hart_id();

  if (syscall_get_i32(0, &index) != MINIRV_OK ||
      syscall_get_i32(1, &round) != MINIRV_OK ||
      index < 0 ||
      index > (i32)USER_TRAP_TEST_WORKERS ||
      round < 0 ||
      round >= (i32)USER_TRAP_TEST_YIELDS) {
    record_failure(1ULL << 1);
    return MINIRV_EINVAL;
  }

  record = &user_trap_test_records[(u32)index];
  if (record->process != current ||
      record->index != (u32)index) {
    record_failure(1ULL << 2);
  }

  (void)atomic_or(&record->hart_mask,
                  1ULL << hart_id);
  (void)atomic_add(&record->yield_count, 1);

  if (index == 0) {
    if (hart_id != 0 || round != 0 ||
        user_trap_test_migration_stage != 0) {
      record_failure(1ULL << 3);
    }
    user_trap_test_migration_stage = 1;
    riscv_memory_fence();
  }

  scheduler_yield();

  hart_id = (u32)riscv_read_hart_id();
  (void)atomic_or(&record->hart_mask,
                  1ULL << hart_id);
  if (process_current() != current ||
      syscall_get_i32(0, &resumed_index) != MINIRV_OK ||
      syscall_get_i32(1, &resumed_round) != MINIRV_OK ||
      resumed_index != index ||
      resumed_round != round) {
    record_failure(1ULL << 4);
  }

  if (index == 0) {
    if (hart_id != 1 ||
        user_trap_test_migration_stage != 1) {
      record_failure(1ULL << 5);
    }
    user_trap_test_migration_stage = 2;
    riscv_memory_fence();
  }

  return ((i64)(u32)index << 8) | (u32)round;
}

__attribute__((noreturn))
static i64 user_trap_exit_handler(void)
{
  i32 status;

  if (syscall_get_i32(0, &status) != MINIRV_OK) {
    record_failure(1ULL << 6);
    status = -1;
  }

  (void)atomic_add(&user_trap_test_exit_calls, 1);
  process_exit(status);
  trap_fail_stop();
}

static void user_process_entry(void *argument)
{
  (void)argument;
  trap_return_to_user();
  trap_fail_stop();
}

__attribute__((unused))
static struct process *create_user_process(
    u32 index,
    vaddr_t entry_address,
    int prepare_trap)
{
  struct process *process =
      process_allocate((struct process *)0);
  struct user_trap_frame *frame;
  i32 result;

  if (process == (struct process *)0) {
    return (struct process *)0;
  }

  result = address_space_map_page(
      process->address_space,
      USER_TRAP_CODE_ADDRESS,
      (paddr_t)(vaddr_t)user_trap_program_start,
      VM_PAGE_READ | VM_PAGE_EXECUTE | VM_PAGE_USER,
      0);
  if (result != MINIRV_OK ||
      address_space_allocate_user(
          process->address_space,
          USER_TRAP_STACK_ADDRESS,
          MINIRV_PAGE_SIZE,
          VM_PAGE_READ | VM_PAGE_WRITE) != MINIRV_OK) {
    process_abort(process);
    return (struct process *)0;
  }

  if (address_space_map_page(
          process->address_space,
          VM_TRAP_FRAME_ADDRESS,
          (paddr_t)(vaddr_t)user_trap_program_start,
          VM_PAGE_READ | VM_PAGE_USER,
          0) != MINIRV_EINVAL) {
    record_failure(1ULL << 7);
    (void)address_space_unmap_page(
        process->address_space,
        VM_TRAP_FRAME_ADDRESS);
  }

  if (prepare_trap != 0) {
    result = trap_prepare_process(
        process, entry_address, USER_TRAP_STACK_TOP);
    if (result != MINIRV_OK) {
      process_abort(process);
      return (struct process *)0;
    }

    if (trap_prepare_process(
            process,
            entry_address,
            USER_TRAP_STACK_TOP) != MINIRV_EBUSY) {
      record_failure(1ULL << 8);
    }

    frame = (struct user_trap_frame *)
        process->user_trap_frame_page;
    frame->a0 = index;
  }

  scheduler_prepare_process(
      process, user_process_entry, (void *)0);
  process_make_runnable(process);

  user_trap_test_records[index].process = process;
  user_trap_test_records[index].yield_count = 0;
  user_trap_test_records[index].hart_mask = 0;
  user_trap_test_records[index].index = index;
  return process;
}

static int initialize_global_test(void)
{
  vaddr_t program_start =
      (vaddr_t)user_trap_program_start;
  vaddr_t program_end =
      (vaddr_t)user_trap_program_end;
  vaddr_t illegal_program =
      (vaddr_t)user_trap_illegal_program;

  memory_system_init();
  vm_system_init();
  interrupt_system_init();
  process_system_init();
  scheduler_system_init();
  trap_system_init();
  syscall_system_init();
  trap_user_system_init();

  if ((program_start & (MINIRV_PAGE_SIZE - 1ULL)) != 0 ||
      program_end <= program_start ||
      program_end - program_start > MINIRV_PAGE_SIZE ||
      illegal_program < program_start ||
      illegal_program >= program_end ||
      syscall_register(USER_TRAP_SYSCALL_YIELD,
                       user_trap_yield_handler) != MINIRV_OK ||
      syscall_register(USER_TRAP_SYSCALL_SUM,
                       user_trap_sum_handler) != MINIRV_OK ||
      syscall_register(USER_TRAP_SYSCALL_EXIT,
                       user_trap_exit_handler) != MINIRV_OK) {
    return 0;
  }

  user_trap_test_initial_free_pages =
      memory_free_pages();
  return 1;
}

#ifdef MINIRV_USER_TRAP_FAIL_STOP_CASE
static void prepare_fail_stop_case(void)
{
#if defined(MINIRV_USER_TRAP_TEST_UNPREPARED)
  if (create_user_process(
          0, USER_TRAP_CODE_ADDRESS, 0) ==
      (struct process *)0) {
    finish_test(1);
  }
#elif defined(MINIRV_USER_TRAP_TEST_INVALID_RETURN)
  struct process *process = create_user_process(
      0, USER_TRAP_CODE_ADDRESS, 1);

  if (process == (struct process *)0) {
    finish_test(1);
  }
  ((struct user_trap_frame *)
       process->user_trap_frame_page)
      ->user_program_counter = USER_TRAP_STACK_ADDRESS;
#elif defined(MINIRV_USER_TRAP_TEST_ILLEGAL_INSTRUCTION)
  vaddr_t illegal_entry = USER_TRAP_CODE_ADDRESS +
      ((vaddr_t)user_trap_illegal_program -
       (vaddr_t)user_trap_program_start);

  if (create_user_process(0, illegal_entry, 1) ==
      (struct process *)0) {
    finish_test(1);
  }
#endif
}
#endif

static void run_fail_stop_case(u32 hart_id)
{
#ifdef MINIRV_USER_TRAP_FAIL_STOP_CASE
  if (hart_id != 0) {
    wait_forever();
  }

#if defined(MINIRV_USER_TRAP_TEST_NO_CURRENT)
  trap_return_to_user();
#else
  (void)scheduler_run_once();
#endif
  finish_test(1);
#else
  (void)hart_id;
#endif
}

#ifndef MINIRV_USER_TRAP_FAIL_STOP_CASE
static void create_worker_processes(void)
{
  u32 index;

  for (index = 1;
       index <= USER_TRAP_TEST_WORKERS;
       ++index) {
    if (create_user_process(
            index, USER_TRAP_CODE_ADDRESS, 1) ==
        (struct process *)0) {
      record_failure(1ULL << 9);
      return;
    }
  }
}

static void validate_and_reap_workers(void)
{
  u64 total_switches = 0;
  u32 hart_id;
  u32 index;

  if (user_trap_test_migration_stage != 2 ||
      user_trap_test_records[0].hart_mask !=
          ((1ULL << 0) | (1ULL << 1)) ||
      user_trap_test_records[0].yield_count != 1) {
    record_failure(1ULL << 10);
  }

  for (hart_id = 0;
       hart_id < MINIRV_USER_TRAP_TEST_HARTS;
       ++hart_id) {
    u64 switches = scheduler_switch_count(hart_id);

    if (switches == 0) {
      record_failure(1ULL << 11);
    }
    total_switches += switches;
  }

  if (total_switches !=
      2ULL +
          USER_TRAP_TEST_WORKERS *
              (USER_TRAP_TEST_YIELDS + 1ULL)) {
    record_failure(1ULL << 12);
  }

  for (index = 1;
       index <= USER_TRAP_TEST_WORKERS;
       ++index) {
    struct user_trap_test_record *record =
        &user_trap_test_records[index];

    if (record->process == (struct process *)0 ||
        record->yield_count != USER_TRAP_TEST_YIELDS ||
        record->hart_mask == 0 ||
        process_state_read(record->process) !=
            PROCESS_ZOMBIE ||
        record->process->exit_status !=
            (i32)(0x40U + index)) {
      record_failure(1ULL << 13);
    }
  }

  if (user_trap_test_sum_calls !=
          USER_TRAP_TEST_WORKERS ||
      user_trap_test_exit_calls !=
          USER_TRAP_TEST_WORKERS + 1ULL) {
    record_failure(1ULL << 14);
  }

  for (index = 1;
       index <= USER_TRAP_TEST_WORKERS;
       ++index) {
    process_reap(user_trap_test_records[index].process);
    user_trap_test_records[index].process =
        (struct process *)0;
  }

  if (scheduler_run_once() != 0 ||
      process_current() != (struct process *)0 ||
      process_count_state(PROCESS_UNUSED) !=
          MINIRV_PROCESS_TABLE_CAPACITY ||
      memory_free_pages() !=
          user_trap_test_initial_free_pages) {
    record_failure(1ULL << 15);
  }

#ifdef MINIRV_USER_TRAP_TEST_FORCE_FAILURE
  record_failure(1ULL << 16);
#endif
}

static void run_positive_case(u32 hart_id)
{
  struct process *migration_process =
      user_trap_test_records[0].process;

  if (hart_id == 0) {
    if (scheduler_run_once() != 1 ||
        user_trap_test_migration_stage != 1 ||
        process_state_read(migration_process) !=
            PROCESS_RUNNABLE) {
      record_failure(1ULL << 17);
    }

    user_trap_test_migration_allow = 1;
    riscv_memory_fence();
    wait_for_counter(&user_trap_test_migration_done, 1);

    if (process_state_read(migration_process) !=
            PROCESS_ZOMBIE ||
        migration_process->exit_status != 0x40) {
      record_failure(1ULL << 18);
    }

    process_reap(migration_process);
    user_trap_test_records[0].process =
        (struct process *)0;
    if (memory_free_pages() !=
        user_trap_test_initial_free_pages) {
      record_failure(1ULL << 19);
    }

    create_worker_processes();
    riscv_memory_fence();
    user_trap_test_work_start = 1;
  } else if (hart_id == 1) {
    wait_for_counter(&user_trap_test_migration_allow, 1);
    if (scheduler_run_once() != 1 ||
        user_trap_test_migration_stage != 2) {
      record_failure(1ULL << 20);
    }
    riscv_memory_fence();
    user_trap_test_migration_done = 1;
    wait_for_counter(&user_trap_test_work_start, 1);
  } else {
    wait_for_counter(&user_trap_test_work_start, 1);
  }

  if (scheduler_run_once() != 1) {
    record_failure(1ULL << 21);
  }
  (void)atomic_add(&user_trap_test_first_dispatches, 1);

  if (hart_id == 0) {
    wait_for_counter(&user_trap_test_first_dispatches,
                     MINIRV_USER_TRAP_TEST_HARTS);
    user_trap_test_continue = 1;
    riscv_memory_fence();
  } else {
    wait_for_counter(&user_trap_test_continue, 1);
  }

  while (process_count_state(PROCESS_ZOMBIE) !=
         USER_TRAP_TEST_WORKERS) {
    (void)scheduler_run_once();
  }

  (void)atomic_add(&user_trap_test_quiescent_harts, 1);
  if (hart_id == 0) {
    wait_for_counter(&user_trap_test_quiescent_harts,
                     MINIRV_USER_TRAP_TEST_HARTS);
    validate_and_reap_workers();
    finish_test(
        user_trap_test_failures == 0
            ? 0
            : first_failure_code(
                  user_trap_test_failures));
  }

  wait_forever();
}
#endif

__attribute__((noreturn))
void kernel_main(u64 hart_id, paddr_t device_tree_address)
{
  if (hart_id >= MINIRV_USER_TRAP_TEST_HARTS ||
      device_tree_address == 0) {
    wait_forever();
  }

  sync_cpu_init();

  if (hart_id == 0) {
    if (initialize_global_test() == 0) {
      finish_test(1);
    }

#ifdef MINIRV_USER_TRAP_FAIL_STOP_CASE
    prepare_fail_stop_case();
#else
    if (create_user_process(
            0, USER_TRAP_CODE_ADDRESS, 1) ==
        (struct process *)0) {
      finish_test(1);
    }
#endif

    riscv_memory_fence();
    user_trap_test_ready = 1;
  } else {
    wait_for_counter(&user_trap_test_ready, 1);
  }

  vm_cpu_init();
  interrupt_cpu_init();
  trap_cpu_init();
  run_fail_stop_case((u32)hart_id);

#ifndef MINIRV_USER_TRAP_FAIL_STOP_CASE
  run_positive_case((u32)hart_id);
#endif

  wait_forever();
}
