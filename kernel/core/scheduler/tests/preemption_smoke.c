#include "../scheduler_internal.h"
#include "../../trap/trap_frame.h"
#include "../../trap/trap_internal.h"
#include "../../trap/user_trap_internal.h"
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
#include "../../sync/sync_internal.h"
#include "../../vm/vm_internal.h"

#ifndef MINIRV_PREEMPTION_TEST_HARTS
#define MINIRV_PREEMPTION_TEST_HARTS 4
#endif

#define PREEMPTION_TEST_HOGS 4U
#define PREEMPTION_TEST_PROCESSES 5U
#define PREEMPTION_TEST_CONTROLLER_ROLE 4U
#define PREEMPTION_TEST_ATTACHED_ROLE 5U
#define PREEMPTION_TEST_SYSCALL_CONTROL 123U
#define PREEMPTION_TEST_SYSCALL_EXIT 124U
#define PREEMPTION_TEST_SYSCALL_ATTACHED 125U
#define PREEMPTION_TEST_CODE_ADDRESS 0x1000ULL
#define PREEMPTION_TEST_SHARED_ADDRESS 0x4000ULL
#define PREEMPTION_TEST_STACK_ADDRESS 0x8000ULL
#define PREEMPTION_TEST_STACK_TOP \
  (PREEMPTION_TEST_STACK_ADDRESS + MINIRV_PAGE_SIZE)
#define PREEMPTION_TEST_RELEASE_INDEX PREEMPTION_TEST_HOGS
#define MINIRV_QEMU_TEST_ADDRESS 0x00100000ULL
#define MINIRV_QEMU_TEST_PASS 0x00005555U
#define MINIRV_QEMU_TEST_FAIL_SIGNATURE 0x00003333U

#if defined(MINIRV_PREEMPTION_TEST_NO_CURRENT) || \
    defined(MINIRV_PREEMPTION_TEST_ENABLED_INTERRUPTS) || \
    defined(MINIRV_PREEMPTION_TEST_ATTACHED_CONTEXT)
#define MINIRV_PREEMPTION_FAIL_STOP_CASE
#endif

extern u8 preemption_program_start[];
extern u8 preemption_program_end[];

struct preemption_test_record {
  struct process *process;
  u32 role;
};

static volatile u64 preemption_test_ready;
static volatile u64 preemption_test_cpu_ready;
static volatile u64 preemption_test_start;
static volatile u64 preemption_test_failures;
static volatile u64 preemption_test_controller_calls;
static volatile u64 preemption_test_exit_calls;
static void *preemption_test_shared_page;
static volatile u64 *preemption_test_shared_words;
static u64 preemption_test_initial_free_pages;
static struct preemption_test_record
    preemption_test_records[PREEMPTION_TEST_ATTACHED_ROLE + 1U];

#ifndef MINIRV_PREEMPTION_FAIL_STOP_CASE
static volatile u64 preemption_test_initial_returns;
static volatile u64 preemption_test_continue;
static volatile u64 preemption_test_quiescent_harts;
#endif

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
  (void)atomic_or(&preemption_test_failures,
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

#ifndef MINIRV_PREEMPTION_FAIL_STOP_CASE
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

static i64 preemption_control_handler(void)
{
  int all_hogs_started = 1;
  i32 marker;
  u32 index;

  if (process_current() !=
          preemption_test_records[
              PREEMPTION_TEST_CONTROLLER_ROLE].process ||
      syscall_get_i32(0, &marker) != MINIRV_OK ||
      marker != 0x45) {
    record_failure(1ULL << 0);
  }

  riscv_memory_fence();
  for (index = 0; index < PREEMPTION_TEST_HOGS; ++index) {
    enum process_state state = process_state_read(
        preemption_test_records[index].process);

    if (preemption_test_shared_words[index] == 0) {
      all_hogs_started = 0;
    }
    if (state != PROCESS_RUNNABLE &&
        state != PROCESS_RUNNING) {
      record_failure(1ULL << 1);
    }
  }

  if (all_hogs_started == 0) {
    return 0;
  }

  preemption_test_shared_words[
      PREEMPTION_TEST_RELEASE_INDEX] = 1;
  riscv_memory_fence();
  (void)atomic_add(&preemption_test_controller_calls, 1);
  return 0x5a;
}

__attribute__((noreturn))
static i64 preemption_exit_handler(void)
{
  i32 status;

  if (syscall_get_i32(0, &status) != MINIRV_OK) {
    record_failure(1ULL << 2);
    status = -1;
  }

  (void)atomic_add(&preemption_test_exit_calls, 1);
  process_exit(status);
  trap_fail_stop();
}

__attribute__((noreturn))
static i64 preemption_attached_handler(void)
{
  (void)riscv_interrupt_disable();
  scheduler_preempt_current();
  trap_fail_stop();
}

static void user_process_entry(void *argument)
{
  (void)argument;
  trap_return_to_user();
  trap_fail_stop();
}

__attribute__((unused))
static struct process *create_user_process(u32 role)
{
  struct process *process =
      process_allocate((struct process *)0);
  struct user_trap_frame *frame;

  if (process == (struct process *)0) {
    return (struct process *)0;
  }

  if (address_space_map_page(
          process->address_space,
          PREEMPTION_TEST_CODE_ADDRESS,
          (paddr_t)(vaddr_t)preemption_program_start,
          VM_PAGE_READ | VM_PAGE_EXECUTE | VM_PAGE_USER,
          0) != MINIRV_OK ||
      address_space_map_page(
          process->address_space,
          PREEMPTION_TEST_SHARED_ADDRESS,
          (paddr_t)(vaddr_t)preemption_test_shared_page,
          VM_PAGE_READ | VM_PAGE_WRITE | VM_PAGE_USER,
          0) != MINIRV_OK ||
      address_space_allocate_user(
          process->address_space,
          PREEMPTION_TEST_STACK_ADDRESS,
          MINIRV_PAGE_SIZE,
          VM_PAGE_READ | VM_PAGE_WRITE) != MINIRV_OK ||
      trap_prepare_process(
          process,
          PREEMPTION_TEST_CODE_ADDRESS,
          PREEMPTION_TEST_STACK_TOP) != MINIRV_OK) {
    process_abort(process);
    return (struct process *)0;
  }

  frame = (struct user_trap_frame *)
      process->user_trap_frame_page;
  frame->a0 = role;
  scheduler_prepare_process(
      process, user_process_entry, (void *)0);
  process_make_runnable(process);
  preemption_test_records[role].process = process;
  preemption_test_records[role].role = role;
  return process;
}

static void enabled_interrupt_preempt_entry(void *argument)
{
  (void)argument;
  scheduler_preempt_current();
  trap_fail_stop();
}

__attribute__((unused))
static struct process *create_enabled_interrupt_process(void)
{
  struct process *process =
      process_allocate((struct process *)0);

  if (process == (struct process *)0) {
    return (struct process *)0;
  }

  scheduler_prepare_process(
      process,
      enabled_interrupt_preempt_entry,
      (void *)0);
  process_make_runnable(process);
  return process;
}

static void clear_shared_page(void)
{
  usize index;

  for (index = 0;
       index < MINIRV_PAGE_SIZE / sizeof(u64);
       ++index) {
    preemption_test_shared_words[index] = 0;
  }
}

static int initialize_global_test(void)
{
  vaddr_t program_start =
      (vaddr_t)preemption_program_start;
  vaddr_t program_end =
      (vaddr_t)preemption_program_end;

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
      syscall_register(PREEMPTION_TEST_SYSCALL_CONTROL,
                       preemption_control_handler) != MINIRV_OK ||
      syscall_register(PREEMPTION_TEST_SYSCALL_EXIT,
                       preemption_exit_handler) != MINIRV_OK ||
      syscall_register(PREEMPTION_TEST_SYSCALL_ATTACHED,
                       preemption_attached_handler) != MINIRV_OK) {
    return 0;
  }

  preemption_test_initial_free_pages =
      memory_free_pages();
  preemption_test_shared_page = page_alloc();
  if (preemption_test_shared_page == (void *)0) {
    return 0;
  }

  preemption_test_shared_words =
      (volatile u64 *)preemption_test_shared_page;
  clear_shared_page();
  return 1;
}

static void prepare_test_processes(void)
{
#if defined(MINIRV_PREEMPTION_TEST_NO_CURRENT)
  return;
#elif defined(MINIRV_PREEMPTION_TEST_ENABLED_INTERRUPTS)
  if (create_enabled_interrupt_process() ==
      (struct process *)0) {
    finish_test(1);
  }
#elif defined(MINIRV_PREEMPTION_TEST_ATTACHED_CONTEXT)
  if (create_user_process(PREEMPTION_TEST_ATTACHED_ROLE) ==
      (struct process *)0) {
    finish_test(1);
  }
#else
  u32 role;

  for (role = 0;
       role < PREEMPTION_TEST_PROCESSES;
       ++role) {
    if (create_user_process(role) ==
        (struct process *)0) {
      finish_test(1);
    }
  }
#endif
}

static void wait_for_all_cpus(u32 hart_id)
{
  u32 index;

  (void)atomic_add(&preemption_test_cpu_ready, 1);
  if (hart_id == 0) {
    wait_for_counter(&preemption_test_cpu_ready,
                     MINIRV_PREEMPTION_TEST_HARTS);

    for (index = 0;
         index < MINIRV_PREEMPTION_TEST_HARTS;
         ++index) {
      if (scheduler_preemption_count(index) != 0) {
        record_failure(1ULL << 3);
      }
    }

    preemption_test_start = 1;
    riscv_memory_fence();
  } else {
    wait_for_counter(&preemption_test_start, 1);
  }
}

static void run_fail_stop_case(u32 hart_id)
{
#ifdef MINIRV_PREEMPTION_FAIL_STOP_CASE
  if (hart_id != 0) {
    wait_forever();
  }

#if defined(MINIRV_PREEMPTION_TEST_NO_CURRENT)
  (void)riscv_interrupt_disable();
  scheduler_preempt_current();
#else
  (void)scheduler_run_once();
#endif
  finish_test(1);
#else
  (void)hart_id;
#endif
}

#ifndef MINIRV_PREEMPTION_FAIL_STOP_CASE
static void validate_and_reap(void)
{
  u64 total_preemptions = 0;
  u32 hart_id;
  u32 role;

  if (preemption_test_controller_calls != 1 ||
      preemption_test_exit_calls !=
          PREEMPTION_TEST_PROCESSES ||
      preemption_test_shared_words[
          PREEMPTION_TEST_RELEASE_INDEX] != 1) {
    record_failure(1ULL << 4);
  }

  for (role = 0; role < PREEMPTION_TEST_HOGS; ++role) {
    if (preemption_test_shared_words[role] == 0) {
      record_failure(1ULL << 5);
    }
  }

  for (hart_id = 0;
       hart_id < MINIRV_PREEMPTION_TEST_HARTS;
       ++hart_id) {
    u64 count = scheduler_preemption_count(hart_id);

    if (count == 0) {
      record_failure(1ULL << 6);
    }
    total_preemptions += count;
  }

  if (total_preemptions < PREEMPTION_TEST_HOGS) {
    record_failure(1ULL << 7);
  }

  for (role = 0;
       role < PREEMPTION_TEST_PROCESSES;
       ++role) {
    struct process *process =
        preemption_test_records[role].process;

    if (process == (struct process *)0 ||
        preemption_test_records[role].role != role ||
        process_state_read(process) != PROCESS_ZOMBIE ||
        process->exit_status != (i32)(0x70U + role)) {
      record_failure(1ULL << 8);
    }
  }

  for (role = 0;
       role < PREEMPTION_TEST_PROCESSES;
       ++role) {
    process_reap(preemption_test_records[role].process);
    preemption_test_records[role].process =
        (struct process *)0;
  }

  page_free(preemption_test_shared_page);
  preemption_test_shared_page = (void *)0;
  preemption_test_shared_words = (volatile u64 *)0;

  if (scheduler_run_once() != 0 ||
      process_current() != (struct process *)0 ||
      process_count_state(PROCESS_UNUSED) !=
          MINIRV_PROCESS_TABLE_CAPACITY ||
      memory_free_pages() !=
          preemption_test_initial_free_pages) {
    record_failure(1ULL << 9);
  }

#ifdef MINIRV_PREEMPTION_TEST_FORCE_FAILURE
  record_failure(1ULL << 10);
#endif
}

static void run_positive_case(u32 hart_id)
{
  if (scheduler_run_once() != 1) {
    record_failure(1ULL << 11);
  }

  (void)atomic_add(&preemption_test_initial_returns, 1);
  if (hart_id == 0) {
    wait_for_counter(&preemption_test_initial_returns,
                     MINIRV_PREEMPTION_TEST_HARTS);
    preemption_test_continue = 1;
    riscv_memory_fence();
  } else {
    wait_for_counter(&preemption_test_continue, 1);
  }

  while (process_count_state(PROCESS_ZOMBIE) !=
         PREEMPTION_TEST_PROCESSES) {
    (void)scheduler_run_once();
  }

  (void)atomic_add(&preemption_test_quiescent_harts, 1);
  if (hart_id == 0) {
    wait_for_counter(&preemption_test_quiescent_harts,
                     MINIRV_PREEMPTION_TEST_HARTS);
    validate_and_reap();
    finish_test(
        preemption_test_failures == 0
            ? 0
            : first_failure_code(
                  preemption_test_failures));
  }

  wait_forever();
}
#endif

__attribute__((noreturn))
void kernel_main(u64 hart_id, paddr_t device_tree_address)
{
  if (hart_id >= MINIRV_PREEMPTION_TEST_HARTS ||
      device_tree_address == 0) {
    wait_forever();
  }

  sync_cpu_init();

  if (hart_id == 0) {
    if (initialize_global_test() == 0) {
      finish_test(1);
    }
    prepare_test_processes();
    riscv_memory_fence();
    preemption_test_ready = 1;
  } else {
    wait_for_counter(&preemption_test_ready, 1);
  }

  vm_cpu_init();
  interrupt_cpu_init();
  trap_cpu_init();

#ifdef MINIRV_PREEMPTION_TEST_TIMER_DISABLED
  interrupt_disable_timer();
#endif

  wait_for_all_cpus((u32)hart_id);
  run_fail_stop_case((u32)hart_id);

#ifndef MINIRV_PREEMPTION_FAIL_STOP_CASE
  run_positive_case((u32)hart_id);
#endif

  wait_forever();
}
