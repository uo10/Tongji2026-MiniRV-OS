#include "process_internal.h"
#include "../../include/api/core/process.h"
#include "../../include/api/io/process_io.h"
#include "../../include/base/error.h"
#include "../arch/riscv/csr.h"
#include "../scheduler/scheduler_internal.h"
#include "../sync/sync_internal.h"
#include "../trap/user_trap_internal.h"

#define PROCESS_FORK_PUBLIC \
  __attribute__((section(".text.process.public")))

__attribute__((noreturn))
static void fork_fail_stop(void)
{
  (void)riscv_interrupt_disable();

  for (;;) {
    riscv_wait_for_interrupt();
  }
}

PROCESS_FORK_PUBLIC
i32 process_fork(void)
{
  struct process *parent;
  struct process *child = (struct process *)0;
  struct address_space *parent_space;
  struct process_io *parent_io;
  struct process_io *child_io;
  process_id_t child_id;
  i32 result;

  if (spinlock_held_count() != 0 ||
      interrupt_disable_depth() != 0) {
    fork_fail_stop();
  }

  parent = process_current();
  if (parent == (struct process *)0) {
    fork_fail_stop();
  }

  spinlock_acquire(&parent->lock);
  if (parent->state != PROCESS_RUNNING ||
      parent->running_hart == MINIRV_PROCESS_NO_HART ||
      parent->address_space ==
          (struct address_space *)0 ||
      parent->user_trap_ready != 1 ||
      parent->user_trap_frame_page == (void *)0 ||
      parent->scheduler_context_ready == 0 ||
      (parent->io != (struct process_io *)0) !=
          (parent->io_destructor !=
           (process_io_destructor_t)0)) {
    spinlock_release(&parent->lock);
    return MINIRV_EINVAL;
  }

  parent_space = parent->address_space;
  parent_io = parent->io;
  spinlock_release(&parent->lock);
  if (parent_io == (struct process_io *)0) {
    return MINIRV_EINVAL;
  }

  result = process_allocate_clone_user(
      parent, parent_space, &child);
  if (result != MINIRV_OK) {
    return result;
  }

  child_io = process_io_clone(parent_io);
  if (child_io == (struct process_io *)0) {
    process_abort(child);
    return MINIRV_ENOMEM;
  }

  result = process_adopt_io(
      child, child_io, process_io_destroy);
  if (result != MINIRV_OK) {
    process_io_destroy(child_io);
    process_abort(child);
    return result;
  }

  result = trap_clone_process(parent, child);
  if (result != MINIRV_OK) {
    process_abort(child);
    return result;
  }

  scheduler_prepare_process(
      child, trap_enter_user_process, (void *)0);

  spinlock_acquire(&child->lock);
  if (child->state != PROCESS_EMBRYO ||
      child->id <= 0 ||
      child->scheduler_context_ready != 1 ||
      child->user_trap_ready != 1 ||
      child->io == (struct process_io *)0) {
    fork_fail_stop();
  }
  child_id = child->id;
  spinlock_release(&child->lock);

  process_make_runnable(child);
  return child_id;
}
