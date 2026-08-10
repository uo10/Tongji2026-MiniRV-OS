#ifndef MINIRV_CORE_SCHEDULER_INTERNAL_H
#define MINIRV_CORE_SCHEDULER_INTERNAL_H

#include "context.h"

struct process;
struct spinlock;

typedef void *(*scheduler_context_suspend_hook_t)(void);
typedef void (*scheduler_context_resume_hook_t)(void *context);
typedef void (*scheduler_context_discard_hook_t)(void);

void scheduler_register_context_hooks(
    scheduler_context_suspend_hook_t suspend_hook,
    scheduler_context_resume_hook_t resume_hook,
    scheduler_context_discard_hook_t discard_hook);

void scheduler_prepare_process(
    struct process *process,
    scheduler_process_entry_t entry,
    void *argument);

int scheduler_run_once(void);

void scheduler_preempt_current(void);

void scheduler_sleep_current(
    void *channel,
    struct spinlock *lock);

__attribute__((noreturn))
void scheduler_finish_current(i32 status);

__attribute__((noreturn))
void scheduler_finish_current_locked(
    i32 status,
    struct spinlock *lock);

u64 scheduler_switch_count(u32 hart_id);
u64 scheduler_preemption_count(u32 hart_id);

#endif
