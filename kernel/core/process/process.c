#include "process_internal.h"
#include "../../../boot/include/boot_config.h"
#include "../../include/api/core/memory.h"
#include "../../include/api/core/process.h"
#include "../../include/api/core/usercopy.h"
#include "../../include/base/constants.h"
#include "../../include/base/error.h"
#include "../arch/riscv/csr.h"
#include "../scheduler/scheduler_internal.h"
#include "../vm/vm_internal.h"

#define PROCESS_PUBLIC \
  __attribute__((section(".text.process.public")))
#define MINIRV_PROCESS_MAX_PID 0x7fffffffU

static volatile u32 process_initialized;
static struct spinlock process_table_lock;
static struct spinlock process_wait_lock;
static struct process
    process_table[MINIRV_PROCESS_TABLE_CAPACITY];
static struct process *
    process_current_by_hart[MINIRV_BOOT_MAX_HARTS];
static struct process *process_system_reaper;
static u32 process_next_id;

__attribute__((noreturn))
static void process_fail_stop(void)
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
    process_fail_stop();
  }

  return (u32)hart_id;
}

static void require_initialized(void)
{
  if (process_initialized == 0) {
    process_fail_stop();
  }
}

static void validate_process_pointer(
    struct process *process)
{
  vaddr_t address = (vaddr_t)process;
  vaddr_t table_start =
      (vaddr_t)&process_table[0];
  vaddr_t table_end =
      (vaddr_t)&process_table[
          MINIRV_PROCESS_TABLE_CAPACITY];

  if (process == (struct process *)0 ||
      address < table_start ||
      address >= table_end ||
      (address - table_start) %
          sizeof(struct process) != 0) {
    process_fail_stop();
  }
}

static void clear_process_fields(struct process *process)
{
  process->state = PROCESS_UNUSED;
  process->id = 0;
  process->parent_id = 0;
  process->kernel_stack = (void *)0;
  process->kernel_stack_top = 0;
  process->address_space = (struct address_space *)0;
  process->user_trap_frame_page = (void *)0;
  process->user_trap_ready = 0;
  process->io = (struct process_io *)0;
  process->io_destructor =
      (process_io_destructor_t)0;
  process->sleep_channel = (void *)0;
  process->exit_status = 0;
  process->killed = 0;
  process->running_hart = MINIRV_PROCESS_NO_HART;
  process->scheduler_context.return_address = 0;
  process->scheduler_context.stack_pointer = 0;
  process->scheduler_context.saved_register_0 = 0;
  process->scheduler_context.saved_register_1 = 0;
  process->scheduler_context.saved_register_2 = 0;
  process->scheduler_context.saved_register_3 = 0;
  process->scheduler_context.saved_register_4 = 0;
  process->scheduler_context.saved_register_5 = 0;
  process->scheduler_context.saved_register_6 = 0;
  process->scheduler_context.saved_register_7 = 0;
  process->scheduler_context.saved_register_8 = 0;
  process->scheduler_context.saved_register_9 = 0;
  process->scheduler_context.saved_register_10 = 0;
  process->scheduler_context.saved_register_11 = 0;
  process->scheduler_entry =
      (scheduler_process_entry_t)0;
  process->scheduler_argument = (void *)0;
  process->scheduler_context_ready = 0;
}

static process_id_t allocate_process_id(void)
{
  process_id_t id;

  if (process_next_id == 0 ||
      process_next_id > MINIRV_PROCESS_MAX_PID) {
    process_fail_stop();
  }

  id = (process_id_t)process_next_id;
  ++process_next_id;
  return id;
}

static process_id_t validated_parent_id(
    struct process *parent)
{
  process_id_t parent_id = 0;

  if (parent == (struct process *)0) {
    return 0;
  }

  validate_process_pointer(parent);
  spinlock_acquire(&parent->lock);
  if ((parent->state != PROCESS_EMBRYO &&
       parent->state != PROCESS_RUNNABLE &&
       parent->state != PROCESS_RUNNING &&
       parent->state != PROCESS_SLEEPING) ||
      parent->id <= 0) {
    process_fail_stop();
  }

  parent_id = parent->id;
  spinlock_release(&parent->lock);
  return parent_id;
}

static void rollback_allocating_process(
    struct process *process)
{
  validate_process_pointer(process);
  spinlock_acquire(&process->lock);
  if (process->state != PROCESS_ALLOCATING ||
      process->kernel_stack != (void *)0 ||
      process->address_space !=
          (struct address_space *)0 ||
      process->user_trap_frame_page != (void *)0 ||
      process->user_trap_ready != 0 ||
      process->io != (struct process_io *)0 ||
      process->io_destructor !=
          (process_io_destructor_t)0) {
    process_fail_stop();
  }

  clear_process_fields(process);
  spinlock_release(&process->lock);
}

static void release_process(
    struct process *process,
    enum process_state expected_state)
{
  struct address_space *address_space;
  void *kernel_stack;
  void *user_trap_frame_page;
  struct process_io *io;
  process_io_destructor_t io_destructor;
  process_id_t process_id;
  u32 index;

  require_initialized();
  validate_process_pointer(process);
  if (process == process_system_reaper) {
    process_fail_stop();
  }
  spinlock_acquire(&process_table_lock);
  spinlock_acquire(&process->lock);
  if (process->state != expected_state ||
      process->running_hart != MINIRV_PROCESS_NO_HART ||
      process->kernel_stack == (void *)0 ||
      process->address_space ==
          (struct address_space *)0 ||
      process->user_trap_ready > 1 ||
      ((process->user_trap_ready != 0) !=
       (process->user_trap_frame_page != (void *)0)) ||
      ((process->io != (struct process_io *)0) !=
       (process->io_destructor !=
        (process_io_destructor_t)0))) {
    process_fail_stop();
  }

  address_space = process->address_space;
  kernel_stack = process->kernel_stack;
  user_trap_frame_page =
      process->user_trap_frame_page;
  io = process->io;
  io_destructor = process->io_destructor;
  process_id = process->id;
  process->state = PROCESS_REAPING;
  process->address_space = (struct address_space *)0;
  process->kernel_stack = (void *)0;
  process->kernel_stack_top = 0;
  process->user_trap_frame_page = (void *)0;
  process->user_trap_ready = 0;
  process->io = (struct process_io *)0;
  process->io_destructor =
      (process_io_destructor_t)0;
  spinlock_release(&process->lock);

  for (index = 0;
       index < MINIRV_PROCESS_TABLE_CAPACITY;
       ++index) {
    struct process *candidate = &process_table[index];

    if (candidate == process) {
      continue;
    }

    spinlock_acquire(&candidate->lock);
    if (candidate->state != PROCESS_UNUSED &&
        candidate->state != PROCESS_REAPING &&
        candidate->parent_id == process_id) {
      process_fail_stop();
    }
    spinlock_release(&candidate->lock);
  }
  spinlock_release(&process_table_lock);

  if (io != (struct process_io *)0) {
    io_destructor(io);
  }
  address_space_destroy(address_space);
  if (user_trap_frame_page != (void *)0) {
    page_free(user_trap_frame_page);
  }
  page_free(kernel_stack);

  spinlock_acquire(&process_table_lock);
  spinlock_acquire(&process->lock);
  if (process->state != PROCESS_REAPING) {
    process_fail_stop();
  }

  clear_process_fields(process);
  spinlock_release(&process->lock);
  spinlock_release(&process_table_lock);
}

PROCESS_PUBLIC
void process_system_init(void)
{
  u32 index;

  if (current_hart_id() != 0 ||
      process_initialized != 0) {
    process_fail_stop();
  }

  spinlock_init(&process_table_lock, "process-table");
  spinlock_init(&process_wait_lock, "process-wait");

  for (index = 0;
       index < MINIRV_PROCESS_TABLE_CAPACITY;
       ++index) {
    spinlock_init(&process_table[index].lock,
                  "process");
    clear_process_fields(&process_table[index]);
  }

  for (index = 0;
       index < MINIRV_BOOT_MAX_HARTS;
       ++index) {
    process_current_by_hart[index] =
        (struct process *)0;
  }

  process_system_reaper = (struct process *)0;
  process_next_id = 1;
  riscv_memory_fence();
  process_initialized = 1;
}

static struct process *reserve_process(
    struct process *parent)
{
  struct process *process = (struct process *)0;
  process_id_t parent_id;
  u32 index;

  require_initialized();

  spinlock_acquire(&process_table_lock);
  parent_id = validated_parent_id(parent);
  for (index = 0;
       index < MINIRV_PROCESS_TABLE_CAPACITY;
       ++index) {
    spinlock_acquire(&process_table[index].lock);
    if (process_table[index].state == PROCESS_UNUSED) {
      process = &process_table[index];
      process->state = PROCESS_ALLOCATING;
      process->id = allocate_process_id();
      process->parent_id = parent_id;
      spinlock_release(&process->lock);
      break;
    }
    spinlock_release(&process_table[index].lock);
  }
  spinlock_release(&process_table_lock);

  if (process == (struct process *)0) {
    return (struct process *)0;
  }

  return process;
}

static void complete_process_allocation(
    struct process *process,
    void *kernel_stack,
    struct address_space *address_space)
{
  validate_process_pointer(process);

  spinlock_acquire(&process->lock);
  if (process->state != PROCESS_ALLOCATING ||
      kernel_stack == (void *)0 ||
      address_space == (struct address_space *)0 ||
      process->kernel_stack != (void *)0 ||
      process->address_space !=
          (struct address_space *)0 ||
      process->user_trap_frame_page != (void *)0 ||
      process->user_trap_ready != 0 ||
      process->io != (struct process_io *)0 ||
      process->io_destructor !=
          (process_io_destructor_t)0) {
    process_fail_stop();
  }

  process->kernel_stack = kernel_stack;
  process->kernel_stack_top =
      (vaddr_t)kernel_stack + MINIRV_PAGE_SIZE;
  process->address_space = address_space;
  process->state = PROCESS_EMBRYO;
  spinlock_release(&process->lock);
}

struct process *process_allocate(struct process *parent)
{
  struct process *process = reserve_process(parent);
  void *kernel_stack;
  struct address_space *address_space;

  if (process == (struct process *)0) {
    return (struct process *)0;
  }

  kernel_stack = page_alloc();
  if (kernel_stack == (void *)0) {
    rollback_allocating_process(process);
    return (struct process *)0;
  }

  address_space = address_space_create();
  if (address_space == (struct address_space *)0) {
    page_free(kernel_stack);
    rollback_allocating_process(process);
    return (struct process *)0;
  }

  complete_process_allocation(
      process, kernel_stack, address_space);

  return process;
}

i32 process_allocate_clone_user(
    struct process *parent,
    const struct address_space *source,
    struct process **result)
{
  struct process *process;
  struct address_space *address_space =
      (struct address_space *)0;
  void *kernel_stack;
  i32 clone_result;

  if (source == (const struct address_space *)0 ||
      result == (struct process **)0) {
    return MINIRV_EINVAL;
  }
  *result = (struct process *)0;

  process = reserve_process(parent);
  if (process == (struct process *)0) {
    return MINIRV_ENOMEM;
  }

  kernel_stack = page_alloc();
  if (kernel_stack == (void *)0) {
    rollback_allocating_process(process);
    return MINIRV_ENOMEM;
  }

  clone_result = address_space_clone_user(
      source, &address_space);
  if (clone_result != MINIRV_OK) {
    if (address_space != (struct address_space *)0) {
      process_fail_stop();
    }
    page_free(kernel_stack);
    rollback_allocating_process(process);
    return clone_result;
  }

  complete_process_allocation(
      process, kernel_stack, address_space);
  *result = process;
  return MINIRV_OK;
}

i32 process_adopt_io(
    struct process *process,
    struct process_io *io,
    process_io_destructor_t destructor)
{
  require_initialized();
  if (process == (struct process *)0 ||
      io == (struct process_io *)0 ||
      destructor == (process_io_destructor_t)0) {
    return MINIRV_EINVAL;
  }

  validate_process_pointer(process);
  spinlock_acquire(&process->lock);
  if (process->state != PROCESS_EMBRYO ||
      process->running_hart != MINIRV_PROCESS_NO_HART ||
      process->io != (struct process_io *)0 ||
      process->io_destructor !=
          (process_io_destructor_t)0) {
    spinlock_release(&process->lock);
    return MINIRV_EBUSY;
  }

  process->io = io;
  process->io_destructor = destructor;
  riscv_memory_fence();
  spinlock_release(&process->lock);
  return MINIRV_OK;
}

i32 process_adopt_current_io(
    struct process_io *io,
    process_io_destructor_t destructor)
{
  struct process *process;

  require_initialized();
  if (io == (struct process_io *)0 ||
      destructor == (process_io_destructor_t)0) {
    return MINIRV_EINVAL;
  }

  process = process_current();
  if (process == (struct process *)0) {
    return MINIRV_EINVAL;
  }

  spinlock_acquire(&process->lock);
  if (process->state != PROCESS_RUNNING ||
      process->running_hart != current_hart_id() ||
      process->scheduler_context_ready != 1 ||
      process->user_trap_ready != 0 ||
      process->user_trap_frame_page != (void *)0 ||
      process->io != (struct process_io *)0 ||
      process->io_destructor !=
          (process_io_destructor_t)0) {
    spinlock_release(&process->lock);
    return MINIRV_EBUSY;
  }

  process->io = io;
  process->io_destructor = destructor;
  riscv_memory_fence();
  spinlock_release(&process->lock);
  return MINIRV_OK;
}

i32 process_detach_current_io(
    struct process_io *expected_io)
{
  struct process *process;

  require_initialized();
  if (expected_io == (struct process_io *)0) {
    return MINIRV_EINVAL;
  }

  process = process_current();
  if (process == (struct process *)0) {
    return MINIRV_EINVAL;
  }

  spinlock_acquire(&process->lock);
  if (process->state != PROCESS_RUNNING ||
      process->running_hart != current_hart_id() ||
      process->scheduler_context_ready != 1 ||
      process->user_trap_ready != 0 ||
      process->user_trap_frame_page != (void *)0 ||
      process->io != expected_io ||
      process->io_destructor ==
          (process_io_destructor_t)0) {
    spinlock_release(&process->lock);
    return MINIRV_EBUSY;
  }

  process->io = (struct process_io *)0;
  process->io_destructor =
      (process_io_destructor_t)0;
  riscv_memory_fence();
  spinlock_release(&process->lock);
  return MINIRV_OK;
}

void process_abort(struct process *process)
{
  release_process(process, PROCESS_EMBRYO);
}

void process_reap(struct process *process)
{
  release_process(process, PROCESS_ZOMBIE);
}

void process_register_system_reaper(
    struct process *process)
{
  require_initialized();
  validate_process_pointer(process);
  if (current_hart_id() != 0 ||
      spinlock_held_count() != 0 ||
      interrupt_disable_depth() != 0) {
    process_fail_stop();
  }
  if (process_current() != (struct process *)0) {
    process_fail_stop();
  }

  spinlock_acquire(&process_wait_lock);
  spinlock_acquire(&process->lock);
  if (process_system_reaper != (struct process *)0 ||
      process->state != PROCESS_EMBRYO ||
      process->id != 1 ||
      process->parent_id != 0 ||
      process->running_hart != MINIRV_PROCESS_NO_HART) {
    process_fail_stop();
  }

  process_system_reaper = process;
  riscv_memory_fence();
  spinlock_release(&process->lock);
  spinlock_release(&process_wait_lock);
}

void process_make_runnable(struct process *process)
{
  require_initialized();
  validate_process_pointer(process);
  spinlock_acquire(&process->lock);
  if (process->state != PROCESS_EMBRYO ||
      process->running_hart != MINIRV_PROCESS_NO_HART) {
    process_fail_stop();
  }

  process->state = PROCESS_RUNNABLE;
  spinlock_release(&process->lock);
}

void process_attach_current(struct process *process)
{
  u32 hart_id;

  require_initialized();
  validate_process_pointer(process);
  interrupt_push_disable();
  hart_id = current_hart_id();

  if (process_current_by_hart[hart_id] !=
      (struct process *)0) {
    process_fail_stop();
  }

  spinlock_acquire(&process->lock);
  if (process->state != PROCESS_RUNNABLE ||
      process->running_hart != MINIRV_PROCESS_NO_HART ||
      process->scheduler_context_ready != 0) {
    process_fail_stop();
  }

  process->state = PROCESS_RUNNING;
  process->running_hart = hart_id;
  process_current_by_hart[hart_id] = process;
  riscv_memory_fence();
  spinlock_release(&process->lock);
  interrupt_pop_restore();
}

struct process *process_detach_current(
    enum process_state next_state,
    void *sleep_channel)
{
  struct process *process;
  u32 hart_id;

  require_initialized();
  if ((next_state == PROCESS_SLEEPING &&
       sleep_channel == (void *)0) ||
      (next_state != PROCESS_SLEEPING &&
       sleep_channel != (void *)0) ||
      (next_state != PROCESS_RUNNABLE &&
       next_state != PROCESS_SLEEPING &&
       next_state != PROCESS_ZOMBIE)) {
    process_fail_stop();
  }

  interrupt_push_disable();
  hart_id = current_hart_id();
  process = process_current_by_hart[hart_id];

  if (process == (struct process *)0) {
    process_fail_stop();
  }

  spinlock_acquire(&process->lock);
  if (process->state != PROCESS_RUNNING ||
      process->running_hart != hart_id ||
      process->scheduler_context_ready != 0) {
    process_fail_stop();
  }

  process->sleep_channel = sleep_channel;
  process->running_hart = MINIRV_PROCESS_NO_HART;
  process->state = next_state;
  process_current_by_hart[hart_id] =
      (struct process *)0;
  riscv_memory_fence();
  spinlock_release(&process->lock);
  interrupt_pop_restore();
  return process;
}

PROCESS_PUBLIC
struct process *process_current(void)
{
  struct process *process;
  u32 hart_id;

  require_initialized();
  interrupt_push_disable();
  hart_id = current_hart_id();
  process = process_current_by_hart[hart_id];

  if (process != (struct process *)0) {
    spinlock_acquire(&process->lock);
    if (process->state != PROCESS_RUNNING ||
        process->running_hart != hart_id) {
      process_fail_stop();
    }
    spinlock_release(&process->lock);
  }

  interrupt_pop_restore();
  return process;
}

PROCESS_PUBLIC
struct address_space *process_current_address_space(void)
{
  struct process *process = process_current();

  if (process == (struct process *)0) {
    return (struct address_space *)0;
  }

  return process->address_space;
}

PROCESS_PUBLIC
struct process_io *process_current_io(void)
{
  struct process *process = process_current();

  if (process == (struct process *)0) {
    return (struct process_io *)0;
  }

  return process->io;
}

PROCESS_PUBLIC
process_id_t process_current_id(void)
{
  struct process *process = process_current();

  if (process == (struct process *)0) {
    return 0;
  }

  return process->id;
}

int process_current_killed(void)
{
  struct process *process;
  int killed;

  require_initialized();
  process = process_current();
  if (process == (struct process *)0) {
    process_fail_stop();
  }

  spinlock_acquire(&process->lock);
  if (process->state != PROCESS_RUNNING ||
      process->running_hart != current_hart_id()) {
    process_fail_stop();
  }
  killed = process->killed != 0;
  spinlock_release(&process->lock);
  return killed;
}

i32 process_kill(process_id_t target_id)
{
  u32 index;

  require_initialized();
  if (spinlock_held_count() != 0 ||
      interrupt_disable_depth() != 0) {
    process_fail_stop();
  }
  if (process_current() == (struct process *)0) {
    process_fail_stop();
  }
  if (target_id <= 0) {
    return MINIRV_EINVAL;
  }
  if (target_id == 1) {
    return MINIRV_EBUSY;
  }

  for (index = 0;
       index < MINIRV_PROCESS_TABLE_CAPACITY;
       ++index) {
    struct process *target = &process_table[index];

    spinlock_acquire(&target->lock);
    if (target->id != target_id ||
        target->state == PROCESS_UNUSED ||
        target->state == PROCESS_REAPING) {
      spinlock_release(&target->lock);
      continue;
    }

    if ((target->state != PROCESS_RUNNABLE &&
         target->state != PROCESS_RUNNING &&
         target->state != PROCESS_SLEEPING) ||
        target->user_trap_ready != 1 ||
        target->user_trap_frame_page == (void *)0) {
      spinlock_release(&target->lock);
      return MINIRV_ENOENT;
    }

    target->killed = 1;
    if (target->state == PROCESS_SLEEPING) {
      target->sleep_channel = (void *)0;
      target->state = PROCESS_RUNNABLE;
    }
    riscv_memory_fence();
    spinlock_release(&target->lock);
    return MINIRV_OK;
  }

  return MINIRV_ENOENT;
}

PROCESS_PUBLIC
void process_wakeup(void *channel)
{
  u32 index;

  require_initialized();
  if (channel == (void *)0) {
    process_fail_stop();
  }

  for (index = 0;
       index < MINIRV_PROCESS_TABLE_CAPACITY;
       ++index) {
    struct process *process = &process_table[index];

    spinlock_acquire(&process->lock);
    if (process->state == PROCESS_SLEEPING &&
        process->sleep_channel == channel) {
      process->sleep_channel = (void *)0;
      process->state = PROCESS_RUNNABLE;
    }
    spinlock_release(&process->lock);
  }
}

PROCESS_PUBLIC
void process_sleep(void *channel, struct spinlock *lock)
{
  struct process *process;

  require_initialized();
  if (channel == (void *)0 ||
      lock == (struct spinlock *)0 ||
      spinlock_holding(lock) == 0 ||
      spinlock_held_count() != 1 ||
      interrupt_disable_depth() != 1) {
    process_fail_stop();
  }

  process = process_current();
  if (process == (struct process *)0) {
    process_fail_stop();
  }
  if (process_current_killed() != 0) {
    spinlock_release(lock);
    process_exit(MINIRV_PROCESS_KILLED_STATUS);
  }

  scheduler_sleep_current(channel, lock);
  if (process_current() != process) {
    process_fail_stop();
  }
  if (process_current_killed() != 0) {
    spinlock_release(lock);
    process_exit(MINIRV_PROCESS_KILLED_STATUS);
  }
}

static void process_wake_reaper_locked(void)
{
  struct process *reaper = process_system_reaper;

  if (spinlock_holding(&process_wait_lock) == 0 ||
      reaper == (struct process *)0) {
    process_fail_stop();
  }

  spinlock_acquire(&reaper->lock);
  if (reaper->id != 1 ||
      reaper->parent_id != 0 ||
      reaper->state == PROCESS_UNUSED ||
      reaper->state == PROCESS_ALLOCATING ||
      reaper->state == PROCESS_ZOMBIE ||
      reaper->state == PROCESS_REAPING) {
    process_fail_stop();
  }

  if (reaper->state == PROCESS_SLEEPING &&
      reaper->sleep_channel == reaper) {
    reaper->sleep_channel = (void *)0;
    reaper->state = PROCESS_RUNNABLE;
  }
  spinlock_release(&reaper->lock);
}

static void process_reparent_children_locked(
    struct process *parent)
{
  struct process *reaper = process_system_reaper;
  process_id_t parent_id;
  process_id_t reaper_id = 0;
  int has_children = 0;
  int adopted_zombie = 0;
  u32 index;

  if (spinlock_holding(&process_wait_lock) == 0) {
    process_fail_stop();
  }

  validate_process_pointer(parent);
  spinlock_acquire(&parent->lock);
  if (parent->state != PROCESS_RUNNING ||
      parent->running_hart != current_hart_id() ||
      parent->id <= 0) {
    process_fail_stop();
  }
  parent_id = parent->id;
  spinlock_release(&parent->lock);

  if (reaper != (struct process *)0) {
    validate_process_pointer(reaper);
    if (reaper == parent) {
      process_fail_stop();
    }

    spinlock_acquire(&reaper->lock);
    if (reaper->id != 1 ||
        reaper->parent_id != 0 ||
        reaper->state == PROCESS_UNUSED ||
        reaper->state == PROCESS_ALLOCATING ||
        reaper->state == PROCESS_ZOMBIE ||
        reaper->state == PROCESS_REAPING) {
      process_fail_stop();
    }
    reaper_id = reaper->id;
    spinlock_release(&reaper->lock);
  }

  for (index = 0;
       index < MINIRV_PROCESS_TABLE_CAPACITY;
       ++index) {
    struct process *candidate = &process_table[index];
    if (candidate == parent) {
      continue;
    }

    spinlock_acquire(&candidate->lock);
    if (candidate->state != PROCESS_UNUSED &&
        candidate->state != PROCESS_REAPING &&
        candidate->parent_id == parent_id) {
      has_children = 1;
      if (reaper != (struct process *)0) {
        if (candidate == reaper) {
          process_fail_stop();
        }
        candidate->parent_id = reaper_id;
        if (candidate->state == PROCESS_ZOMBIE) {
          adopted_zombie = 1;
        }
      }
    }
    spinlock_release(&candidate->lock);
  }

  if (has_children != 0 && reaper == (struct process *)0) {
    process_fail_stop();
  }
  if (adopted_zombie != 0) {
    process_wake_reaper_locked();
  }
}

PROCESS_PUBLIC
void process_exit(i32 status)
{
  struct process *process;
  struct process_io *io;
  process_io_destructor_t io_destructor;

  require_initialized();
  if (spinlock_held_count() != 0 ||
      interrupt_disable_depth() != 0) {
    process_fail_stop();
  }

  process = process_current();
  if (process == (struct process *)0) {
    process_fail_stop();
  }

  spinlock_acquire(&process_wait_lock);
  process_reparent_children_locked(process);
  spinlock_release(&process_wait_lock);

  spinlock_acquire(&process->lock);
  if ((process->io != (struct process_io *)0) !=
      (process->io_destructor !=
       (process_io_destructor_t)0)) {
    process_fail_stop();
  }
  io = process->io;
  io_destructor = process->io_destructor;
  process->io = (struct process_io *)0;
  process->io_destructor =
      (process_io_destructor_t)0;
  spinlock_release(&process->lock);

  if (io != (struct process_io *)0) {
    io_destructor(io);
  }

  spinlock_acquire(&process_wait_lock);
  scheduler_finish_current_locked(
      status,
      &process_wait_lock);
}

PROCESS_PUBLIC
i32 process_wait(vaddr_t user_status_address)
{
  struct process *parent;
  struct address_space *parent_space;
  process_id_t parent_id;

  require_initialized();
  if (spinlock_held_count() != 0 ||
      interrupt_disable_depth() != 0) {
    process_fail_stop();
  }

  parent = process_current();
  parent_space = process_current_address_space();
  parent_id = process_current_id();
  if (parent == (struct process *)0 ||
      parent_space == (struct address_space *)0 ||
      parent_id <= 0) {
    process_fail_stop();
  }

  spinlock_acquire(&process_wait_lock);
  for (;;) {
    int has_children = 0;
    u32 index;

    for (index = 0;
         index < MINIRV_PROCESS_TABLE_CAPACITY;
         ++index) {
      struct process *child = &process_table[index];
      process_id_t child_id;
      i32 child_status;

      if (child == parent) {
        continue;
      }

      spinlock_acquire(&child->lock);
      if (child->state == PROCESS_UNUSED ||
          child->state == PROCESS_REAPING ||
          child->parent_id != parent_id) {
        spinlock_release(&child->lock);
        continue;
      }

      has_children = 1;
      if (child->state != PROCESS_ZOMBIE ||
          child->running_hart !=
              MINIRV_PROCESS_NO_HART) {
        spinlock_release(&child->lock);
        continue;
      }

      child_id = child->id;
      child_status = child->exit_status;
      spinlock_release(&child->lock);

      if (user_status_address != 0 &&
          copy_to_user(
              parent_space,
              user_status_address,
              &child_status,
              sizeof(child_status)) != MINIRV_OK) {
        spinlock_release(&process_wait_lock);
        return MINIRV_EFAULT;
      }

      spinlock_release(&process_wait_lock);
      process_reap(child);
      return child_id;
    }

    if (has_children == 0) {
      spinlock_release(&process_wait_lock);
      return MINIRV_ENOENT;
    }

    process_sleep(parent, &process_wait_lock);
  }
}

enum process_state process_state_read(
    struct process *process)
{
  enum process_state state;

  require_initialized();
  validate_process_pointer(process);
  spinlock_acquire(&process->lock);
  state = process->state;
  spinlock_release(&process->lock);
  return state;
}

process_id_t process_parent_id(
    struct process *process)
{
  process_id_t parent_id;

  require_initialized();
  validate_process_pointer(process);
  spinlock_acquire(&process->lock);
  parent_id = process->parent_id;
  spinlock_release(&process->lock);
  return parent_id;
}

void *process_kernel_stack_base(
    struct process *process)
{
  void *kernel_stack;

  require_initialized();
  validate_process_pointer(process);
  spinlock_acquire(&process->lock);
  kernel_stack = process->kernel_stack;
  spinlock_release(&process->lock);
  return kernel_stack;
}

vaddr_t process_kernel_stack_top(
    struct process *process)
{
  vaddr_t kernel_stack_top;

  require_initialized();
  validate_process_pointer(process);
  spinlock_acquire(&process->lock);
  kernel_stack_top = process->kernel_stack_top;
  spinlock_release(&process->lock);
  return kernel_stack_top;
}

u32 process_table_capacity(void)
{
  require_initialized();
  return MINIRV_PROCESS_TABLE_CAPACITY;
}

u32 process_count_state(enum process_state state)
{
  u32 count = 0;
  u32 index;

  require_initialized();

  for (index = 0;
       index < MINIRV_PROCESS_TABLE_CAPACITY;
       ++index) {
    spinlock_acquire(&process_table[index].lock);
    if (process_table[index].state == state) {
      ++count;
    }
    spinlock_release(&process_table[index].lock);
  }

  return count;
}

u32 process_observation_snapshot(
    struct process_observation *observations,
    u32 capacity)
{
  u32 count = 0;
  u32 index;

  require_initialized();
  if (observations == (struct process_observation *)0 ||
      capacity == 0) {
    return 0;
  }

  for (index = 0;
       index < MINIRV_PROCESS_TABLE_CAPACITY &&
       count < capacity;
       ++index) {
    struct process *process = &process_table[index];

    spinlock_acquire(&process->lock);
    if (process->state == PROCESS_RUNNABLE ||
        process->state == PROCESS_RUNNING ||
        process->state == PROCESS_SLEEPING ||
        process->state == PROCESS_ZOMBIE) {
      observations[count].id = process->id;
      observations[count].parent_id = process->parent_id;
      observations[count].state = process->state;
      observations[count].running_hart =
          process->running_hart;
      ++count;
    }
    spinlock_release(&process->lock);
  }

  return count;
}

void process_scheduler_prepare(
    struct process *process,
    vaddr_t initial_program_counter,
    scheduler_process_entry_t entry,
    void *argument)
{
  require_initialized();
  validate_process_pointer(process);

  if (initial_program_counter == 0 ||
      entry == (scheduler_process_entry_t)0) {
    process_fail_stop();
  }

  spinlock_acquire(&process->lock);
  if (process->state != PROCESS_EMBRYO ||
      process->kernel_stack == (void *)0 ||
      process->kernel_stack_top == 0 ||
      process->running_hart != MINIRV_PROCESS_NO_HART ||
      process->scheduler_context_ready != 0) {
    process_fail_stop();
  }

  process->scheduler_context.return_address =
      initial_program_counter;
  process->scheduler_context.stack_pointer =
      process->kernel_stack_top & ~0xFULL;
  process->scheduler_context.saved_register_0 = 0;
  process->scheduler_context.saved_register_1 = 0;
  process->scheduler_context.saved_register_2 = 0;
  process->scheduler_context.saved_register_3 = 0;
  process->scheduler_context.saved_register_4 = 0;
  process->scheduler_context.saved_register_5 = 0;
  process->scheduler_context.saved_register_6 = 0;
  process->scheduler_context.saved_register_7 = 0;
  process->scheduler_context.saved_register_8 = 0;
  process->scheduler_context.saved_register_9 = 0;
  process->scheduler_context.saved_register_10 = 0;
  process->scheduler_context.saved_register_11 = 0;
  process->scheduler_entry = entry;
  process->scheduler_argument = argument;
  process->scheduler_context_ready = 1;
  spinlock_release(&process->lock);
}

struct process *process_scheduler_claim_next(
    u32 start_index,
    u32 *next_index)
{
  u32 hart_id;
  u32 offset;

  require_initialized();
  if (start_index >= MINIRV_PROCESS_TABLE_CAPACITY ||
      next_index == (u32 *)0) {
    process_fail_stop();
  }

  interrupt_push_disable();
  hart_id = current_hart_id();
  if (process_current_by_hart[hart_id] !=
          (struct process *)0 ||
      spinlock_held_count() != 0) {
    process_fail_stop();
  }
  interrupt_pop_restore();

  for (offset = 0;
       offset < MINIRV_PROCESS_TABLE_CAPACITY;
       ++offset) {
    u32 index =
        (start_index + offset) %
        MINIRV_PROCESS_TABLE_CAPACITY;
    struct process *process = &process_table[index];

    spinlock_acquire(&process->lock);
    if (process->state != PROCESS_RUNNABLE) {
      spinlock_release(&process->lock);
      continue;
    }

    if (process->scheduler_context_ready == 0 ||
        process->scheduler_entry ==
            (scheduler_process_entry_t)0 ||
        process->running_hart !=
            MINIRV_PROCESS_NO_HART) {
      process_fail_stop();
    }

    process->state = PROCESS_RUNNING;
    process->running_hart = hart_id;
    process_current_by_hart[hart_id] = process;
    *next_index =
        (index + 1U) %
        MINIRV_PROCESS_TABLE_CAPACITY;
    riscv_memory_fence();
    return process;
  }

  return (struct process *)0;
}

struct process *process_scheduler_current_locked(void)
{
  struct process *process;
  u32 hart_id;

  require_initialized();
  hart_id = current_hart_id();
  process = process_current_by_hart[hart_id];

  if (process == (struct process *)0 ||
      spinlock_holding(&process->lock) == 0 ||
      spinlock_held_count() != 1 ||
      process->state != PROCESS_RUNNING ||
      process->running_hart != hart_id) {
    process_fail_stop();
  }

  return process;
}

void process_scheduler_unlock_current(
    struct process *process)
{
  if (process_scheduler_current_locked() != process) {
    process_fail_stop();
  }

  spinlock_release(&process->lock);
}

struct process *process_scheduler_depart_current(
    enum process_state next_state,
    void *sleep_channel,
    i32 exit_status)
{
  struct process *process;
  u32 hart_id;

  require_initialized();
  if ((next_state == PROCESS_SLEEPING &&
       sleep_channel == (void *)0) ||
      (next_state != PROCESS_SLEEPING &&
       sleep_channel != (void *)0) ||
      (next_state != PROCESS_RUNNABLE &&
       next_state != PROCESS_SLEEPING &&
       next_state != PROCESS_ZOMBIE) ||
      spinlock_held_count() != 0 ||
      interrupt_disable_depth() != 0) {
    process_fail_stop();
  }

  interrupt_push_disable();
  hart_id = current_hart_id();
  process = process_current_by_hart[hart_id];
  if (process == (struct process *)0) {
    process_fail_stop();
  }

  spinlock_acquire(&process->lock);
  if (process->state != PROCESS_RUNNING ||
      process->running_hart != hart_id ||
      process->scheduler_context_ready == 0) {
    process_fail_stop();
  }

  if (next_state == PROCESS_SLEEPING &&
      process->killed != 0) {
    next_state = PROCESS_RUNNABLE;
    sleep_channel = (void *)0;
  }

  process->sleep_channel = sleep_channel;
  process->running_hart = MINIRV_PROCESS_NO_HART;
  process->state = next_state;
  if (next_state == PROCESS_ZOMBIE) {
    process->exit_status = exit_status;
  }
  process_current_by_hart[hart_id] =
      (struct process *)0;
  riscv_memory_fence();
  interrupt_pop_restore();
  return process;
}

struct process *
process_scheduler_depart_current_releasing_lock(
    enum process_state next_state,
    void *sleep_channel,
    i32 exit_status,
    struct spinlock *released_lock)
{
  struct process *process;
  u32 hart_id;

  require_initialized();
  if ((next_state == PROCESS_SLEEPING &&
       sleep_channel == (void *)0) ||
      (next_state != PROCESS_SLEEPING &&
       sleep_channel != (void *)0) ||
      (next_state != PROCESS_SLEEPING &&
       next_state != PROCESS_ZOMBIE) ||
      released_lock == (struct spinlock *)0 ||
      spinlock_holding(released_lock) == 0 ||
      spinlock_held_count() != 1 ||
      interrupt_disable_depth() != 1) {
    process_fail_stop();
  }

  hart_id = current_hart_id();
  process = process_current_by_hart[hart_id];
  if (process == (struct process *)0 ||
      released_lock == &process->lock) {
    process_fail_stop();
  }

  spinlock_acquire(&process->lock);
  if (process->state != PROCESS_RUNNING ||
      process->running_hart != hart_id ||
      process->scheduler_context_ready == 0) {
    process_fail_stop();
  }

  if (next_state == PROCESS_SLEEPING &&
      process->killed != 0) {
    next_state = PROCESS_RUNNABLE;
    sleep_channel = (void *)0;
  }

  process->sleep_channel = sleep_channel;
  process->running_hart = MINIRV_PROCESS_NO_HART;
  process->state = next_state;
  if (next_state == PROCESS_ZOMBIE) {
    process->exit_status = exit_status;
  }
  process_current_by_hart[hart_id] =
      (struct process *)0;
  riscv_memory_fence();
  spinlock_release(released_lock);
  return process;
}

void process_scheduler_wake_parent(
    struct process *process)
{
  process_id_t parent_id;
  u32 hart_id;
  u32 index;

  require_initialized();
  validate_process_pointer(process);
  hart_id = current_hart_id();

  if (spinlock_holding(&process->lock) == 0 ||
      spinlock_held_count() != 1 ||
      process_current_by_hart[hart_id] !=
          (struct process *)0 ||
      process->state != PROCESS_ZOMBIE ||
      process->running_hart !=
          MINIRV_PROCESS_NO_HART) {
    process_fail_stop();
  }

  parent_id = process->parent_id;
  if (parent_id == 0) {
    return;
  }

  for (index = 0;
       index < MINIRV_PROCESS_TABLE_CAPACITY;
       ++index) {
    struct process *parent = &process_table[index];

    if (parent == process) {
      continue;
    }

    spinlock_acquire(&parent->lock);
    if (parent->state != PROCESS_UNUSED &&
        parent->state != PROCESS_REAPING &&
        parent->id == parent_id) {
      if (parent->state == PROCESS_SLEEPING &&
          parent->sleep_channel == parent) {
        parent->sleep_channel = (void *)0;
        parent->state = PROCESS_RUNNABLE;
      }
      spinlock_release(&parent->lock);
      return;
    }
    spinlock_release(&parent->lock);
  }

  process_fail_stop();
}

void process_scheduler_complete_switch(
    struct process *process)
{
  u32 hart_id;

  require_initialized();
  validate_process_pointer(process);
  hart_id = current_hart_id();

  if (spinlock_holding(&process->lock) == 0 ||
      spinlock_held_count() != 1 ||
      process_current_by_hart[hart_id] !=
          (struct process *)0 ||
      process->state == PROCESS_RUNNING ||
      process->running_hart !=
          MINIRV_PROCESS_NO_HART) {
    process_fail_stop();
  }

  spinlock_release(&process->lock);
}
