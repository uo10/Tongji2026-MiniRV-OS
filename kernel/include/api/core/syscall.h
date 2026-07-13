#ifndef MINIRV_CORE_SYSCALL_H
#define MINIRV_CORE_SYSCALL_H

#include "../../base/types.h"

typedef i64 (*syscall_handler_t)(void);

void syscall_system_init(void);
void syscall_dispatch(void);

i32 syscall_register(u32 syscall_id,
                     syscall_handler_t handler);

i32 syscall_get_i32(i32 argument_index,
                    i32 *value);

i32 syscall_get_address(i32 argument_index,
                        vaddr_t *value);

i32 syscall_get_string(i32 argument_index,
                       char *buffer,
                       usize maximum_length);

#endif

