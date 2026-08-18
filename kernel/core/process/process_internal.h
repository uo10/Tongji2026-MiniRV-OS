#ifndef MINIRV_CORE_PROCESS_INTERNAL_H
#define MINIRV_CORE_PROCESS_INTERNAL_H

#include "../../include/api/core/process.h"
#include "../scheduler/context.h"
#include "../sync/sync_internal.h"

#define MINIRV_PROCESS_TABLE_CAPACITY 64U
#define MINIRV_PROCESS_NO_HART ((u32)~0U)
#define MINIRV_PROCESS_KILLED_STATUS (-1)

enum process_state {
  PROCESS_UNUSED = 0,
  PROCESS_ALLOCATING,
  PROCESS_EMBRYO,
  PROCESS_RUNNABLE,
  PROCESS_RUNNING,
  PROCESS_SLEEPING,
  PROCESS_ZOMBIE,
  PROCESS_REAPING
};

struct process_observation {
  process_id_t id;
  process_id_t parent_id;
  enum process_state state;
  u32 running_hart;
};

typedef void (*process_io_destructor_t)(
    struct process_io *io);

struct process {
  struct spinlock lock;
  enum process_state state;
  process_id_t id;
  process_id_t parent_id;
  void *kernel_stack;
  vaddr_t kernel_stack_top;
  struct address_space *address_space;
  void *user_trap_frame_page;
  u32 user_trap_ready;
  struct process_io *io;
  process_io_destructor_t io_destructor;
  void *sleep_channel;
  i32 exit_status;
  u32 killed;
  u32 running_hart;
  struct scheduler_context scheduler_context;
  scheduler_process_entry_t scheduler_entry;
  void *scheduler_argument;
  u32 scheduler_context_ready;
};

struct process *process_allocate(struct process *parent);
i32 process_allocate_clone_user(
    struct process *parent,
    const struct address_space *source,
    struct process **result);

i32 process_adopt_io(
    struct process *process,
    struct process_io *io,
    process_io_destructor_t destructor);

i32 process_adopt_current_io(
    struct process_io *io,
    process_io_destructor_t destructor);

i32 process_detach_current_io(
    struct process_io *expected_io);

void process_abort(struct process *process);
void process_reap(struct process *process);
void process_register_system_reaper(
    struct process *process);
i32 process_kill(process_id_t target_id);
int process_current_killed(void);

void process_make_runnable(struct process *process);
void process_attach_current(struct process *process);
struct process *process_detach_current(
    enum process_state next_state,
    void *sleep_channel);

enum process_state process_state_read(
    struct process *process);
process_id_t process_parent_id(
    struct process *process);
void *process_kernel_stack_base(
    struct process *process);
vaddr_t process_kernel_stack_top(
    struct process *process);

u32 process_table_capacity(void);
u32 process_count_state(enum process_state state);
u32 process_observation_snapshot(
    struct process_observation *observations,
    u32 capacity);

void process_scheduler_prepare(
    struct process *process,
    vaddr_t initial_program_counter,
    scheduler_process_entry_t entry,
    void *argument);

struct process *process_scheduler_claim_next(
    u32 start_index,
    u32 *next_index);

struct process *process_scheduler_current_locked(void);
void process_scheduler_unlock_current(
    struct process *process);

struct process *process_scheduler_depart_current(
    enum process_state next_state,
    void *sleep_channel,
    i32 exit_status);

struct process *
process_scheduler_depart_current_releasing_lock(
    enum process_state next_state,
    void *sleep_channel,
    i32 exit_status,
    struct spinlock *released_lock);

void process_scheduler_wake_parent(
    struct process *process);

void process_scheduler_complete_switch(
    struct process *process);

#endif
