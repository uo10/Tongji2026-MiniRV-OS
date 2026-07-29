#ifndef MINIRV_CORE_PROCESS_INTERNAL_H
#define MINIRV_CORE_PROCESS_INTERNAL_H

#include "../../include/api/core/process.h"
#include "../sync/sync_internal.h"

#define MINIRV_PROCESS_TABLE_CAPACITY 64U
#define MINIRV_PROCESS_NO_HART ((u32)~0U)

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

struct process {
  struct spinlock lock;
  enum process_state state;
  process_id_t id;
  process_id_t parent_id;
  void *kernel_stack;
  vaddr_t kernel_stack_top;
  struct address_space *address_space;
  struct process_io *io;
  void *sleep_channel;
  i32 exit_status;
  u32 killed;
  u32 running_hart;
};

struct process *process_allocate(struct process *parent);
void process_abort(struct process *process);
void process_reap(struct process *process);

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

#endif
