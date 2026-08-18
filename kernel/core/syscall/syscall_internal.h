#ifndef MINIRV_CORE_SYSCALL_INTERNAL_H
#define MINIRV_CORE_SYSCALL_INTERNAL_H

#include "../../include/base/types.h"

#define MINIRV_SYSCALL_ARGUMENT_COUNT 6
#define MINIRV_SYSCALL_NO_HART ((u32)~0U)

struct address_space;

typedef void (*syscall_observer_t)(
    u64 syscall_id,
    int completed,
    i64 return_value);

struct syscall_context {
  u64 arguments[MINIRV_SYSCALL_ARGUMENT_COUNT];
  u64 syscall_id;
  i64 return_value;
  struct address_space *address_space;
  u32 active;
  u32 dispatching;
  u32 attached_hart;
};

void syscall_context_begin(struct syscall_context *context);
struct syscall_context *syscall_context_suspend(void);
void syscall_context_resume(struct syscall_context *context);
void syscall_context_discard(void);
void syscall_context_end(void);
int syscall_context_system_ready(void);
void syscall_register_observer(syscall_observer_t observer);

#endif
