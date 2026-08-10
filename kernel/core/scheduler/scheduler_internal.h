#ifndef MINIRV_CORE_SCHEDULER_INTERNAL_H
#define MINIRV_CORE_SCHEDULER_INTERNAL_H

#include "context.h"

struct process;
struct spinlock;

void scheduler_prepare_process(
    struct process *process,
    scheduler_process_entry_t entry,
    void *argument);

int scheduler_run_once(void);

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

#endif
