#include "syscall_internal.h"
#include "../../../boot/include/boot_config.h"
#include "../../include/api/core/sync.h"
#include "../../include/api/core/syscall.h"
#include "../../include/api/core/usercopy.h"
#include "../../include/base/constants.h"
#include "../../include/base/error.h"
#include "../arch/riscv/csr.h"
#include "../sync/sync_internal.h"

#define SYSCALL_PUBLIC \
  __attribute__((section(".text.syscall.public")))

struct syscall_cpu_state {
  struct syscall_context *context;
};

static volatile u32 syscall_initialized;
static struct spinlock syscall_table_lock;
static syscall_handler_t
    syscall_handlers[MINIRV_MAX_SYSCALLS];
static syscall_observer_t syscall_observer;
static struct syscall_cpu_state
    syscall_cpu_states[MINIRV_BOOT_MAX_HARTS];

__attribute__((noreturn))
static void syscall_fail_stop(void)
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
    syscall_fail_stop();
  }

  return (u32)hart_id;
}

static void require_initialized(void)
{
  if (syscall_initialized == 0) {
    syscall_fail_stop();
  }
}

static struct syscall_cpu_state *current_cpu_state(void)
{
  require_initialized();
  return &syscall_cpu_states[current_hart_id()];
}

static struct syscall_context *current_handler_context(void)
{
  struct syscall_context *context;
  u32 hart_id;

  interrupt_push_disable();
  context = current_cpu_state()->context;
  if (context == (struct syscall_context *)0) {
    interrupt_pop_restore();
    return (struct syscall_context *)0;
  }

  hart_id = current_hart_id();
  if (context->active == 0 ||
      context->attached_hart != hart_id) {
    syscall_fail_stop();
  }

  if (context->dispatching == 0) {
    interrupt_pop_restore();
    return (struct syscall_context *)0;
  }

  interrupt_pop_restore();
  return context;
}

SYSCALL_PUBLIC
void syscall_system_init(void)
{
  u32 index;

  if (current_hart_id() != 0 || syscall_initialized != 0) {
    syscall_fail_stop();
  }

  spinlock_init(&syscall_table_lock, "syscall-table");

  for (index = 0; index < MINIRV_MAX_SYSCALLS; ++index) {
    syscall_handlers[index] = (syscall_handler_t)0;
  }
  syscall_observer = (syscall_observer_t)0;

  riscv_memory_fence();
  syscall_initialized = 1;
}

void syscall_register_observer(syscall_observer_t observer)
{
  require_initialized();
  syscall_observer = observer;
  riscv_memory_fence();
}

SYSCALL_PUBLIC
i32 syscall_register(u32 syscall_id,
                     syscall_handler_t handler)
{
  i32 result = MINIRV_OK;

  require_initialized();

  if (syscall_id == 0 ||
      syscall_id >= MINIRV_MAX_SYSCALLS ||
      handler == (syscall_handler_t)0) {
    return MINIRV_EINVAL;
  }

  spinlock_acquire(&syscall_table_lock);

  if (syscall_handlers[syscall_id] !=
      (syscall_handler_t)0) {
    result = MINIRV_EEXIST;
  } else {
    syscall_handlers[syscall_id] = handler;
  }

  spinlock_release(&syscall_table_lock);
  return result;
}

void syscall_context_begin(struct syscall_context *context)
{
  struct syscall_cpu_state *state;
  u32 hart_id;

  interrupt_push_disable();
  state = current_cpu_state();
  hart_id = current_hart_id();
  if (context == (struct syscall_context *)0 ||
      state->context != (struct syscall_context *)0 ||
      context->active != 0) {
    syscall_fail_stop();
  }

  context->return_value = MINIRV_ENOSYS;
  context->dispatching = 0;
  context->active = 1;
  context->attached_hart = hart_id;
  state->context = context;
  riscv_memory_fence();
  interrupt_pop_restore();
}

struct syscall_context *syscall_context_suspend(void)
{
  struct syscall_cpu_state *state;
  struct syscall_context *context;
  u32 hart_id;

  interrupt_push_disable();
  state = current_cpu_state();
  context = state->context;
  hart_id = current_hart_id();
  if (context == (struct syscall_context *)0) {
    interrupt_pop_restore();
    return (struct syscall_context *)0;
  }

  if (context->active == 0 ||
      context->attached_hart != hart_id) {
    syscall_fail_stop();
  }

  state->context = (struct syscall_context *)0;
  context->attached_hart = MINIRV_SYSCALL_NO_HART;
  riscv_memory_fence();
  interrupt_pop_restore();
  return context;
}

void syscall_context_resume(struct syscall_context *context)
{
  struct syscall_cpu_state *state;
  u32 hart_id;

  interrupt_push_disable();
  state = current_cpu_state();
  hart_id = current_hart_id();
  if (state->context != (struct syscall_context *)0) {
    syscall_fail_stop();
  }

  if (context == (struct syscall_context *)0) {
    interrupt_pop_restore();
    return;
  }

  if (context->active == 0 ||
      context->attached_hart != MINIRV_SYSCALL_NO_HART) {
    syscall_fail_stop();
  }

  context->attached_hart = hart_id;
  state->context = context;
  riscv_memory_fence();
  interrupt_pop_restore();
}

void syscall_context_discard(void)
{
  struct syscall_cpu_state *state;
  struct syscall_context *context;
  u32 hart_id;

  interrupt_push_disable();
  state = current_cpu_state();
  context = state->context;
  if (context == (struct syscall_context *)0) {
    interrupt_pop_restore();
    return;
  }

  hart_id = current_hart_id();
  if (context->active == 0 ||
      context->attached_hart != hart_id) {
    syscall_fail_stop();
  }

  state->context = (struct syscall_context *)0;
  context->active = 0;
  context->dispatching = 0;
  context->attached_hart = MINIRV_SYSCALL_NO_HART;
  riscv_memory_fence();
  interrupt_pop_restore();
}

void syscall_context_end(void)
{
  struct syscall_cpu_state *state;
  struct syscall_context *context;
  u32 hart_id;

  interrupt_push_disable();
  state = current_cpu_state();
  context = state->context;
  hart_id = current_hart_id();
  if (context == (struct syscall_context *)0 ||
      context->active == 0 ||
      context->dispatching != 0 ||
      context->attached_hart != hart_id) {
    syscall_fail_stop();
  }

  state->context = (struct syscall_context *)0;
  context->active = 0;
  context->attached_hart = MINIRV_SYSCALL_NO_HART;
  riscv_memory_fence();
  interrupt_pop_restore();
}

int syscall_context_system_ready(void)
{
  riscv_memory_fence();
  return syscall_initialized != 0;
}

SYSCALL_PUBLIC
void syscall_dispatch(void)
{
  struct syscall_context *context;
  syscall_handler_t handler = (syscall_handler_t)0;
  i64 return_value = MINIRV_ENOSYS;
  u32 hart_id;

  interrupt_push_disable();
  context = current_cpu_state()->context;
  hart_id = current_hart_id();
  if (context == (struct syscall_context *)0 ||
      context->active == 0 ||
      context->attached_hart != hart_id ||
      context->dispatching != 0) {
    syscall_fail_stop();
  }

  context->dispatching = 1;
  riscv_memory_fence();
  interrupt_pop_restore();

  if (context->syscall_id < MINIRV_MAX_SYSCALLS) {
    spinlock_acquire(&syscall_table_lock);
    handler = syscall_handlers[context->syscall_id];
    spinlock_release(&syscall_table_lock);
  }
  if (syscall_observer != (syscall_observer_t)0) {
    syscall_observer(context->syscall_id,
                     0,
                     MINIRV_ENOSYS);
  }

  if (handler != (syscall_handler_t)0) {
    return_value = handler();
  }

  interrupt_push_disable();
  hart_id = current_hart_id();
  if (current_cpu_state()->context != context ||
      context->active == 0 ||
      context->attached_hart != hart_id) {
    syscall_fail_stop();
  }

  context->return_value = return_value;
  context->dispatching = 0;
  riscv_memory_fence();
  interrupt_pop_restore();

  if (syscall_observer != (syscall_observer_t)0) {
    syscall_observer(context->syscall_id,
                     1,
                     return_value);
  }
}

SYSCALL_PUBLIC
i32 syscall_get_i32(i32 argument_index,
                    i32 *value)
{
  struct syscall_context *context =
      current_handler_context();

  if (value == (i32 *)0 ||
      argument_index < 0 ||
      argument_index >= MINIRV_SYSCALL_ARGUMENT_COUNT) {
    return MINIRV_EINVAL;
  }

  if (context == (struct syscall_context *)0) {
    return MINIRV_EBUSY;
  }

  *value = (i32)(u32)context->arguments[argument_index];
  return MINIRV_OK;
}

SYSCALL_PUBLIC
i32 syscall_get_address(i32 argument_index,
                        vaddr_t *value)
{
  struct syscall_context *context =
      current_handler_context();

  if (value == (vaddr_t *)0 ||
      argument_index < 0 ||
      argument_index >= MINIRV_SYSCALL_ARGUMENT_COUNT) {
    return MINIRV_EINVAL;
  }

  if (context == (struct syscall_context *)0) {
    return MINIRV_EBUSY;
  }

  *value = (vaddr_t)context->arguments[argument_index];
  return MINIRV_OK;
}

SYSCALL_PUBLIC
i32 syscall_get_string(i32 argument_index,
                       char *buffer,
                       usize maximum_length)
{
  struct syscall_context *context =
      current_handler_context();
  vaddr_t user_address;
  i32 result;

  if (buffer == (char *)0 || maximum_length == 0) {
    return MINIRV_EINVAL;
  }

  result = syscall_get_address(argument_index,
                               &user_address);
  if (result != MINIRV_OK) {
    return result;
  }

  if (context == (struct syscall_context *)0 ||
      context->address_space ==
          (struct address_space *)0) {
    return MINIRV_EFAULT;
  }

  return copy_string_from_user(context->address_space,
                               buffer,
                               user_address,
                               maximum_length);
}
