#include "scheduler_internal.h"
#include "context.h"
#include "../../../boot/include/boot_config.h"
#include "../../include/api/core/process.h"
#include "../../include/api/core/scheduler.h"
#include "../arch/riscv/csr.h"
#include "../process/process_internal.h"
#include "../sync/sync_internal.h"

#define SCHEDULER_PUBLIC \
  __attribute__((section(".text.scheduler.public")))

struct scheduler_cpu_state {
  struct scheduler_context context;
  u32 dispatching;
  u32 next_process_index;
  u32 interrupts_enabled_before_dispatch;
  u64 switch_count;
  u64 preemption_count;
};

static volatile u32 scheduler_initialized;
static struct scheduler_cpu_state
    scheduler_cpu_states[MINIRV_BOOT_MAX_HARTS];
static scheduler_context_suspend_hook_t
    scheduler_suspend_hook;
static scheduler_context_resume_hook_t
    scheduler_resume_hook;
static scheduler_context_discard_hook_t
    scheduler_discard_hook;
static scheduler_idle_observer_t scheduler_idle_observer;

__attribute__((noreturn))
static void scheduler_fail_stop(void)
{
  (void)riscv_interrupt_disable();

  for (;;) {
    riscv_wait_for_interrupt();
  }
}

static u32 current_hart_id(void)
{
  u64 hart_id = riscv_read_hart_id();

  if (hart_id >= MINIRV_BOOT_MAX_HARTS) {
    scheduler_fail_stop();
  }

  return (u32)hart_id;
}

static struct scheduler_cpu_state *
require_current_cpu(void)
{
  u32 hart_id = current_hart_id();

  if (scheduler_initialized == 0) {
    scheduler_fail_stop();
  }

  return &scheduler_cpu_states[hart_id];
}

static void clear_context(struct scheduler_context *context)
{
  context->return_address = 0;
  context->stack_pointer = 0;
  context->saved_register_0 = 0;
  context->saved_register_1 = 0;
  context->saved_register_2 = 0;
  context->saved_register_3 = 0;
  context->saved_register_4 = 0;
  context->saved_register_5 = 0;
  context->saved_register_6 = 0;
  context->saved_register_7 = 0;
  context->saved_register_8 = 0;
  context->saved_register_9 = 0;
  context->saved_register_10 = 0;
  context->saved_register_11 = 0;
}

static void *suspend_attached_context(void)
{
  if (scheduler_suspend_hook ==
      (scheduler_context_suspend_hook_t)0) {
    return (void *)0;
  }

  return scheduler_suspend_hook();
}

static void resume_attached_context(void *context)
{
  if (context == (void *)0) {
    return;
  }

  if (scheduler_resume_hook ==
      (scheduler_context_resume_hook_t)0) {
    scheduler_fail_stop();
  }

  scheduler_resume_hook(context);
}

static void discard_attached_context(void)
{
  if (scheduler_discard_hook !=
      (scheduler_context_discard_hook_t)0) {
    scheduler_discard_hook();
  }
}

__attribute__((noreturn))
static void scheduler_process_bootstrap(void)
{
  struct process *process =
      process_scheduler_current_locked();
  scheduler_process_entry_t entry =
      process->scheduler_entry;
  void *argument = process->scheduler_argument;

  if (entry == (scheduler_process_entry_t)0 ||
      process->scheduler_context_ready == 0) {
    scheduler_fail_stop();
  }

  process_scheduler_unlock_current(process);
  entry(argument);
  scheduler_fail_stop();
}

SCHEDULER_PUBLIC
void scheduler_system_init(void)
{
  u32 capacity;
  u32 hart_id;

  if (current_hart_id() != 0 ||
      scheduler_initialized != 0 ||
      process_current() != (struct process *)0) {
    scheduler_fail_stop();
  }

  capacity = process_table_capacity();
  if (capacity == 0) {
    scheduler_fail_stop();
  }

  for (hart_id = 0;
       hart_id < MINIRV_BOOT_MAX_HARTS;
       ++hart_id) {
    struct scheduler_cpu_state *cpu =
        &scheduler_cpu_states[hart_id];

    clear_context(&cpu->context);
    cpu->dispatching = 0;
    cpu->next_process_index = hart_id % capacity;
    cpu->interrupts_enabled_before_dispatch = 0;
    cpu->switch_count = 0;
    cpu->preemption_count = 0;
  }

  scheduler_suspend_hook =
      (scheduler_context_suspend_hook_t)0;
  scheduler_resume_hook =
      (scheduler_context_resume_hook_t)0;
  scheduler_discard_hook =
      (scheduler_context_discard_hook_t)0;
  scheduler_idle_observer =
      (scheduler_idle_observer_t)0;

  riscv_memory_fence();
  scheduler_initialized = 1;
}

void scheduler_register_context_hooks(
    scheduler_context_suspend_hook_t suspend_hook,
    scheduler_context_resume_hook_t resume_hook,
    scheduler_context_discard_hook_t discard_hook)
{
  struct scheduler_cpu_state *cpu =
      require_current_cpu();

  if (current_hart_id() != 0 ||
      cpu->dispatching != 0 ||
      process_current() != (struct process *)0 ||
      suspend_hook == (scheduler_context_suspend_hook_t)0 ||
      resume_hook == (scheduler_context_resume_hook_t)0 ||
      discard_hook == (scheduler_context_discard_hook_t)0 ||
      scheduler_suspend_hook !=
          (scheduler_context_suspend_hook_t)0 ||
      scheduler_resume_hook !=
          (scheduler_context_resume_hook_t)0 ||
      scheduler_discard_hook !=
          (scheduler_context_discard_hook_t)0) {
    scheduler_fail_stop();
  }

  scheduler_suspend_hook = suspend_hook;
  scheduler_resume_hook = resume_hook;
  scheduler_discard_hook = discard_hook;
  riscv_memory_fence();
}

void scheduler_register_idle_observer(
    scheduler_idle_observer_t observer)
{
  struct scheduler_cpu_state *cpu =
      require_current_cpu();

  if (current_hart_id() != 0 ||
      cpu->dispatching != 0 ||
      process_current() != (struct process *)0 ||
      spinlock_held_count() != 0 ||
      interrupt_disable_depth() != 0 ||
      observer == (scheduler_idle_observer_t)0 ||
      scheduler_idle_observer !=
          (scheduler_idle_observer_t)0) {
    scheduler_fail_stop();
  }

  scheduler_idle_observer = observer;
  riscv_memory_fence();
}

void scheduler_prepare_process(
    struct process *process,
    scheduler_process_entry_t entry,
    void *argument)
{
  (void)require_current_cpu();

  if (entry == (scheduler_process_entry_t)0) {
    scheduler_fail_stop();
  }

  process_scheduler_prepare(
      process,
      (vaddr_t)scheduler_process_bootstrap,
      entry,
      argument);
}

int scheduler_run_once(void)
{
  struct scheduler_cpu_state *cpu =
      require_current_cpu();
  struct process *process;
  u32 next_index;

  if (cpu->dispatching != 0 ||
      process_current() != (struct process *)0 ||
      spinlock_held_count() != 0 ||
      interrupt_disable_depth() != 0) {
    scheduler_fail_stop();
  }

  cpu->interrupts_enabled_before_dispatch =
      interrupt_is_enabled() != 0;
  process = process_scheduler_claim_next(
      cpu->next_process_index,
      &next_index);
  if (process == (struct process *)0) {
    cpu->interrupts_enabled_before_dispatch = 0;
    return 0;
  }

  cpu->next_process_index = next_index;
  cpu->dispatching = 1;
  ++cpu->switch_count;
  scheduler_context_switch(
      &cpu->context,
      &process->scheduler_context);
  process_scheduler_complete_switch(process);
  if (cpu->interrupts_enabled_before_dispatch != 0) {
    riscv_interrupt_enable();
  } else {
    (void)riscv_interrupt_disable();
  }
  cpu->interrupts_enabled_before_dispatch = 0;
  cpu->dispatching = 0;
  return 1;
}

SCHEDULER_PUBLIC
void scheduler_run(void)
{
  (void)require_current_cpu();

  for (;;) {
    if (scheduler_run_once() == 0) {
      if (interrupt_is_enabled() == 0) {
        scheduler_fail_stop();
      }
      riscv_wait_for_interrupt();
      if (current_hart_id() == 0 &&
          scheduler_idle_observer !=
              (scheduler_idle_observer_t)0) {
        scheduler_idle_observer();
      }
    }
  }
}

static void reschedule_current(int is_preemption)
{
  struct scheduler_cpu_state *cpu =
      require_current_cpu();
  struct process *process;
  void *attached_context;

  if (cpu->dispatching == 0 ||
      spinlock_held_count() != 0 ||
      interrupt_disable_depth() != 0 ||
      (is_preemption != 0 &&
       interrupt_is_enabled() != 0)) {
    scheduler_fail_stop();
  }

  attached_context = suspend_attached_context();
  if (is_preemption != 0 &&
      attached_context != (void *)0) {
    scheduler_fail_stop();
  }

  if (is_preemption != 0) {
    ++cpu->preemption_count;
  }

  process = process_scheduler_depart_current(
      PROCESS_RUNNABLE,
      (void *)0,
      0);
  scheduler_context_switch(
      &process->scheduler_context,
      &cpu->context);
  resume_attached_context(attached_context);
  process_scheduler_unlock_current(process);

  if (is_preemption != 0) {
    (void)riscv_interrupt_disable();
  }
}

SCHEDULER_PUBLIC
void scheduler_yield(void)
{
  reschedule_current(0);
}

void scheduler_preempt_current(void)
{
  reschedule_current(1);
}

void scheduler_sleep_current(
    void *channel,
    struct spinlock *lock)
{
  struct scheduler_cpu_state *cpu =
      require_current_cpu();
  struct process *process;
  void *attached_context;

  if (cpu->dispatching == 0 ||
      channel == (void *)0 ||
      lock == (struct spinlock *)0 ||
      spinlock_holding(lock) == 0 ||
      spinlock_held_count() != 1 ||
      interrupt_disable_depth() != 1) {
    scheduler_fail_stop();
  }

  attached_context = suspend_attached_context();
  process =
      process_scheduler_depart_current_releasing_lock(
          PROCESS_SLEEPING,
          channel,
          0,
          lock);
  scheduler_context_switch(
      &process->scheduler_context,
      &cpu->context);
  process_scheduler_unlock_current(process);
  spinlock_acquire(lock);
  resume_attached_context(attached_context);
}

__attribute__((noreturn))
void scheduler_finish_current(i32 status)
{
  struct scheduler_cpu_state *cpu =
      require_current_cpu();
  struct process *process;

  if (cpu->dispatching == 0 ||
      spinlock_held_count() != 0 ||
      interrupt_disable_depth() != 0) {
    scheduler_fail_stop();
  }

  discard_attached_context();
  process = process_scheduler_depart_current(
      PROCESS_ZOMBIE,
      (void *)0,
      status);
  scheduler_context_switch(
      &process->scheduler_context,
      &cpu->context);
  scheduler_fail_stop();
}

__attribute__((noreturn))
void scheduler_finish_current_locked(
    i32 status,
    struct spinlock *lock)
{
  struct scheduler_cpu_state *cpu =
      require_current_cpu();
  struct process *process;

  if (cpu->dispatching == 0 ||
      lock == (struct spinlock *)0 ||
      spinlock_holding(lock) == 0 ||
      spinlock_held_count() != 1 ||
      interrupt_disable_depth() != 1) {
    scheduler_fail_stop();
  }

  discard_attached_context();
  process =
      process_scheduler_depart_current_releasing_lock(
          PROCESS_ZOMBIE,
          (void *)0,
          status,
          lock);
  process_scheduler_wake_parent(process);
  scheduler_context_switch(
      &process->scheduler_context,
      &cpu->context);
  scheduler_fail_stop();
}

u64 scheduler_switch_count(u32 hart_id)
{
  if (scheduler_initialized == 0 ||
      hart_id >= MINIRV_BOOT_MAX_HARTS) {
    scheduler_fail_stop();
  }

  riscv_memory_fence();
  return scheduler_cpu_states[hart_id].switch_count;
}

u64 scheduler_preemption_count(u32 hart_id)
{
  if (scheduler_initialized == 0 ||
      hart_id >= MINIRV_BOOT_MAX_HARTS) {
    scheduler_fail_stop();
  }

  riscv_memory_fence();
  return scheduler_cpu_states[hart_id].preemption_count;
}
