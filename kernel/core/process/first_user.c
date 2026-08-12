#include "first_user_internal.h"
#include "exec_internal.h"
#include "process_internal.h"
#include "../../include/api/core/memory.h"
#include "../../include/api/core/process.h"
#include "../../include/api/io/process_io.h"
#include "../../include/api/io/storage.h"
#include "../../include/base/error.h"
#include "../arch/riscv/csr.h"
#include "../scheduler/scheduler_internal.h"
#include "../sync/sync_internal.h"
#include "../trap/user_trap_internal.h"

#define PROCESS_FIRST_USER_PUBLIC \
  __attribute__((section(".text.process.public")))

static const char first_user_path[] = "/init";
static const char first_user_argument[] = "init";
static const char *const first_user_arguments[] = {
    first_user_argument,
    (const char *)0};

static volatile u32 first_user_requested;
static volatile u32 first_user_ready;
static struct process *first_user_process;

__attribute__((noreturn))
static void first_user_fail_stop(void)
{
  (void)riscv_interrupt_disable();

  for (;;) {
    riscv_wait_for_interrupt();
  }
}

i32 process_prepare_first_user_current(void)
{
  struct process_user_image image;
  struct address_space *replaced_space =
      (struct address_space *)0;
  struct process_io *io = (struct process_io *)0;
  struct process *process;
  i32 result;

  image.space = (struct address_space *)0;
  image.entry_address = 0;
  image.stack_pointer = 0;
  image.argument_vector = 0;
  image.argument_count = 0;

  if (spinlock_held_count() != 0 ||
      interrupt_disable_depth() != 0) {
    return MINIRV_EBUSY;
  }

  process = process_current();
  if (process == (struct process *)0) {
    return MINIRV_EINVAL;
  }

  result = filesystem_init_late();
  if (result != MINIRV_OK) {
    return result;
  }

  io = process_io_create();
  if (io == (struct process_io *)0) {
    return MINIRV_ENOMEM;
  }

  result = process_user_image_load_kernel(
      first_user_path,
      first_user_arguments,
      &image);
  if (result != MINIRV_OK) {
    process_io_destroy(io);
    return result;
  }

  result = process_adopt_current_io(
      io, process_io_destroy);
  if (result != MINIRV_OK) {
    process_user_image_destroy(&image);
    process_io_destroy(io);
    return result;
  }

  result = trap_prepare_current_process(
      process,
      image.space,
      image.entry_address,
      image.stack_pointer,
      image.argument_count,
      image.argument_vector,
      &replaced_space);
  if (result != MINIRV_OK) {
    if (process_detach_current_io(io) != MINIRV_OK) {
      first_user_fail_stop();
    }
    process_user_image_destroy(&image);
    process_io_destroy(io);
    return result;
  }

  image.space = (struct address_space *)0;
  address_space_destroy(replaced_space);
  return MINIRV_OK;
}

__attribute__((noreturn))
static void first_user_entry(void *argument)
{
  if (argument != (void *)0 ||
      process_current() != first_user_process ||
      process_current_id() != 1 ||
      first_user_ready != 0 ||
      process_prepare_first_user_current() != MINIRV_OK) {
    first_user_fail_stop();
  }

  riscv_memory_fence();
  first_user_ready = 1;
  trap_enter_user_process((void *)0);
}

PROCESS_FIRST_USER_PUBLIC
void process_create_first_user(void)
{
  struct process *process;

  if (riscv_read_hart_id() != 0 ||
      process_current() != (struct process *)0 ||
      spinlock_held_count() != 0 ||
      interrupt_disable_depth() != 0 ||
      first_user_requested != 0 ||
      first_user_ready != 0 ||
      first_user_process != (struct process *)0) {
    first_user_fail_stop();
  }

  process = process_allocate((struct process *)0);
  if (process == (struct process *)0) {
    first_user_fail_stop();
  }

  spinlock_acquire(&process->lock);
  if (process->state != PROCESS_EMBRYO ||
      process->id != 1 ||
      process->parent_id != 0) {
    first_user_fail_stop();
  }
  spinlock_release(&process->lock);

  process_register_system_reaper(process);
  scheduler_prepare_process(
      process, first_user_entry, (void *)0);
  first_user_process = process;
  riscv_memory_fence();
  first_user_requested = 1;
  process_make_runnable(process);
}
