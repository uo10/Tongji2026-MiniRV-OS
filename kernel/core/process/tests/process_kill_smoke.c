#include "../exec_internal.h"
#include "../process_internal.h"
#include "../../../include/api/core/memory.h"
#include "../../../include/api/core/process.h"
#include "../../../include/api/core/scheduler.h"
#include "../../../include/api/core/syscall.h"
#include "../../../include/api/core/trap.h"
#include "../../../include/base/constants.h"
#include "../../../include/base/error.h"
#include "../../arch/riscv/csr.h"
#include "../../interrupt/interrupt_internal.h"
#include "../../scheduler/scheduler_internal.h"
#include "../../sync/sync_internal.h"
#include "../../trap/trap_frame.h"
#include "../../trap/user_trap_internal.h"
#include "../../vm/vm_internal.h"

#ifndef MINIRV_PROCESS_KILL_TEST_HARTS
#define MINIRV_PROCESS_KILL_TEST_HARTS 4
#endif

#define KILL_TEST_CODE_ADDRESS 0x1000ULL
#define KILL_TEST_STACK_ADDRESS 0x5000ULL
#define KILL_TEST_STACK_TOP \
  (KILL_TEST_STACK_ADDRESS + MINIRV_PAGE_SIZE)

#define KILL_TEST_SYSCALL_REPORT 118U
#define KILL_TEST_SYSCALL_SLEEP 119U
#define KILL_TEST_SYSCALL_WAIT_READY 120U
#define KILL_TEST_SYSCALL_FAILURE 121U

#define KILL_TEST_ROLE_CONTROLLER 1
#define KILL_TEST_ROLE_SLEEPER 2
#define KILL_TEST_ROLE_RUNNER 3
#define KILL_TEST_ROLE_ZOMBIE 4

#define MINIRV_QEMU_TEST_ADDRESS 0x00100000ULL
#define MINIRV_QEMU_TEST_PASS 0x00005555U
#define MINIRV_QEMU_TEST_FAIL_SIGNATURE 0x00003333U

#if defined(MINIRV_PROCESS_KILL_TEST_NO_CURRENT) || \
    defined(MINIRV_PROCESS_KILL_TEST_LOCKED)
#define MINIRV_PROCESS_KILL_FAIL_STOP_CASE
#endif

extern void process_kill_test_program_start(void);
extern void process_kill_test_program_end(void);

static volatile u64 kill_test_ready;
static struct spinlock kill_test_lock;

#ifndef MINIRV_PROCESS_KILL_FAIL_STOP_CASE
static u64 kill_test_sleep_channel;
static volatile u64 kill_test_quiescent_harts;
static volatile u64 kill_test_failures;
static volatile u64 kill_test_failure_reports;
static volatile u64 kill_test_sleeper_ready;
static volatile u64 kill_test_runner_ready;
static volatile u64 kill_test_runner_running_observed;
static struct process *kill_test_pid_one;
static struct process *kill_test_controller;
static struct process *kill_test_sleeper;
static struct process *kill_test_runner;
static struct process *kill_test_zombie;
static u64 kill_test_initial_free_pages;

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
      : "r"(&kill_test_failures), "r"(failure_mask)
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

#ifdef MINIRV_PROCESS_KILL_FAIL_STOP_CASE
#ifdef MINIRV_PROCESS_KILL_TEST_LOCKED
static void locked_kill_entry(void *argument)
{
  (void)argument;
  spinlock_acquire(&kill_test_lock);
  (void)process_kill(2);
  finish_test(1);
}
#endif

static int prepare_fail_stop_case(void)
{
#ifdef MINIRV_PROCESS_KILL_TEST_LOCKED
  struct process *caller =
      process_allocate((struct process *)0);

  if (caller == (struct process *)0) {
    return 0;
  }
  scheduler_prepare_process(
      caller, locked_kill_entry, (void *)0);
  process_make_runnable(caller);
#endif
  return 1;
}
#else
static i64 report_handler(void)
{
  i32 role = 0;

  if (syscall_get_i32(0, &role) != MINIRV_OK ||
      role != KILL_TEST_ROLE_RUNNER ||
      process_current() != kill_test_runner) {
    record_failure(1ULL << 0);
    return MINIRV_EINVAL;
  }
  kill_test_runner_ready = 1;
  riscv_memory_fence();
  return MINIRV_OK;
}

static i64 sleep_handler(void)
{
  if (process_current() != kill_test_sleeper) {
    record_failure(1ULL << 1);
    return MINIRV_EINVAL;
  }

  spinlock_acquire(&kill_test_lock);
  kill_test_sleeper_ready = 1;
  riscv_memory_fence();
  process_sleep(&kill_test_sleep_channel,
                &kill_test_lock);

  record_failure(1ULL << 2);
  spinlock_release(&kill_test_lock);
  process_exit(0x7f);
  return MINIRV_EFAULT;
}

static i64 wait_ready_handler(void)
{
  if (process_current() != kill_test_controller) {
    record_failure(1ULL << 3);
    return MINIRV_EINVAL;
  }

  while (kill_test_sleeper_ready == 0 ||
         kill_test_runner_ready == 0 ||
         process_state_read(kill_test_sleeper) !=
             PROCESS_SLEEPING ||
         process_state_read(kill_test_runner) !=
             PROCESS_RUNNING ||
         process_state_read(kill_test_zombie) !=
             PROCESS_ZOMBIE) {
    scheduler_yield();
  }
  kill_test_runner_running_observed = 1;
  riscv_memory_fence();
  return MINIRV_OK;
}

static i64 failure_handler(void)
{
  (void)atomic_add(&kill_test_failure_reports, 1);
  process_exit(0x7f);
  return MINIRV_EFAULT;
}

static int prepare_user_process(
    struct process *process,
    i32 role,
    i64 argument_1,
    i64 argument_2,
    i64 argument_3,
    i64 argument_4)
{
  struct user_trap_frame *frame;
  vaddr_t program_start =
      (vaddr_t)process_kill_test_program_start;
  vaddr_t program_end =
      (vaddr_t)process_kill_test_program_end;

  if (process == (struct process *)0 ||
      (program_start & (MINIRV_PAGE_SIZE - 1ULL)) != 0 ||
      program_end <= program_start ||
      program_end - program_start > MINIRV_PAGE_SIZE ||
      address_space_map_page(
          process->address_space,
          KILL_TEST_CODE_ADDRESS,
          (paddr_t)program_start,
          VM_PAGE_READ | VM_PAGE_EXECUTE | VM_PAGE_USER,
          0) != MINIRV_OK ||
      address_space_allocate_user(
          process->address_space,
          KILL_TEST_STACK_ADDRESS,
          MINIRV_PAGE_SIZE,
          VM_PAGE_READ | VM_PAGE_WRITE) != MINIRV_OK ||
      trap_prepare_process(
          process,
          KILL_TEST_CODE_ADDRESS,
          KILL_TEST_STACK_TOP) != MINIRV_OK) {
    return 0;
  }

  frame = (struct user_trap_frame *)
      process->user_trap_frame_page;
  if (frame == (struct user_trap_frame *)0) {
    return 0;
  }
  frame->a0 = (u64)(i64)role;
  frame->a1 = (u64)argument_1;
  frame->a2 = (u64)argument_2;
  frame->a3 = (u64)argument_3;
  frame->a4 = (u64)argument_4;
  scheduler_prepare_process(
      process, trap_enter_user_process, (void *)0);
  return 1;
}

static int prepare_positive_case(void)
{
  kill_test_pid_one =
      process_allocate((struct process *)0);
  kill_test_controller =
      process_allocate((struct process *)0);
  kill_test_sleeper =
      process_allocate((struct process *)0);
  kill_test_runner =
      process_allocate((struct process *)0);
  kill_test_zombie =
      process_allocate((struct process *)0);

  if (kill_test_pid_one == (struct process *)0 ||
      kill_test_controller == (struct process *)0 ||
      kill_test_sleeper == (struct process *)0 ||
      kill_test_runner == (struct process *)0 ||
      kill_test_zombie == (struct process *)0 ||
      kill_test_pid_one->id != 1 ||
      prepare_user_process(
          kill_test_controller,
          KILL_TEST_ROLE_CONTROLLER,
          kill_test_sleeper->id,
          kill_test_runner->id,
          kill_test_zombie->id,
          kill_test_controller->id) == 0 ||
      prepare_user_process(
          kill_test_sleeper,
          KILL_TEST_ROLE_SLEEPER,
          0, 0, 0, 0) == 0 ||
      prepare_user_process(
          kill_test_runner,
          KILL_TEST_ROLE_RUNNER,
          0, 0, 0, 0) == 0 ||
      prepare_user_process(
          kill_test_zombie,
          KILL_TEST_ROLE_ZOMBIE,
          0, 0, 0, 0) == 0) {
    return 0;
  }

  process_make_runnable(kill_test_controller);
  process_make_runnable(kill_test_sleeper);
  process_make_runnable(kill_test_runner);
  process_make_runnable(kill_test_zombie);
  return 1;
}

static int all_user_processes_are_zombies(void)
{
  return process_state_read(kill_test_controller) ==
             PROCESS_ZOMBIE &&
         process_state_read(kill_test_sleeper) ==
             PROCESS_ZOMBIE &&
         process_state_read(kill_test_runner) ==
             PROCESS_ZOMBIE &&
         process_state_read(kill_test_zombie) ==
             PROCESS_ZOMBIE;
}

static void validate_and_reap(void)
{
  if (kill_test_sleeper_ready == 0 ||
      kill_test_runner_ready == 0 ||
      kill_test_runner_running_observed == 0 ||
      kill_test_failure_reports != 0 ||
      kill_test_controller->exit_status !=
          MINIRV_PROCESS_KILLED_STATUS ||
      kill_test_sleeper->exit_status !=
          MINIRV_PROCESS_KILLED_STATUS ||
      kill_test_runner->exit_status !=
          MINIRV_PROCESS_KILLED_STATUS ||
      kill_test_zombie->exit_status != 0x704) {
    record_failure(1ULL << 4);
  }

  process_reap(kill_test_controller);
  process_reap(kill_test_sleeper);
  process_reap(kill_test_runner);
  process_reap(kill_test_zombie);
  process_abort(kill_test_pid_one);

  if (scheduler_run_once() != 0 ||
      process_count_state(PROCESS_UNUSED) !=
          MINIRV_PROCESS_TABLE_CAPACITY ||
      memory_free_pages() !=
          kill_test_initial_free_pages) {
    record_failure(1ULL << 5);
  }

#ifdef MINIRV_PROCESS_KILL_TEST_FORCE_FAILURE
  record_failure(1ULL << 6);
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
  spinlock_init(&kill_test_lock, "kill-test");

#ifdef MINIRV_PROCESS_KILL_FAIL_STOP_CASE
  return prepare_fail_stop_case();
#else
  if (process_syscalls_register() != MINIRV_OK ||
      syscall_register(
          KILL_TEST_SYSCALL_REPORT,
          report_handler) != MINIRV_OK ||
      syscall_register(
          KILL_TEST_SYSCALL_SLEEP,
          sleep_handler) != MINIRV_OK ||
      syscall_register(
          KILL_TEST_SYSCALL_WAIT_READY,
          wait_ready_handler) != MINIRV_OK ||
      syscall_register(
          KILL_TEST_SYSCALL_FAILURE,
          failure_handler) != MINIRV_OK) {
    return 0;
  }
  kill_test_initial_free_pages = memory_free_pages();
  return prepare_positive_case();
#endif
}

__attribute__((noreturn))
void kernel_main(u64 hart_id, paddr_t device_tree_address)
{
  if (hart_id >= MINIRV_PROCESS_KILL_TEST_HARTS ||
      device_tree_address == 0) {
    wait_forever();
  }

  sync_cpu_init();
  if (hart_id == 0) {
    if (initialize_global_test() == 0) {
      finish_test(1);
    }
    riscv_memory_fence();
    kill_test_ready = 1;
  } else {
    while (kill_test_ready == 0) {
      __asm__ volatile("nop");
    }
    riscv_memory_fence();
  }

  vm_cpu_init();
  interrupt_cpu_init();
  trap_cpu_init();

#ifdef MINIRV_PROCESS_KILL_FAIL_STOP_CASE
  if (hart_id == 0) {
#ifdef MINIRV_PROCESS_KILL_TEST_NO_CURRENT
    (void)process_kill(2);
#else
    (void)scheduler_run_once();
#endif
    finish_test(1);
  }
#else
  while (all_user_processes_are_zombies() == 0) {
    (void)scheduler_run_once();
  }

  (void)atomic_add(&kill_test_quiescent_harts, 1);
  if (hart_id == 0) {
    while (kill_test_quiescent_harts !=
           MINIRV_PROCESS_KILL_TEST_HARTS) {
      __asm__ volatile("nop");
    }
    riscv_memory_fence();
    validate_and_reap();
    finish_test(
        kill_test_failures == 0
            ? 0
            : first_failure_code(kill_test_failures));
  }
#endif

  wait_forever();
}
