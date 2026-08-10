#ifndef MINIRV_CORE_USER_TRAP_INTERNAL_H
#define MINIRV_CORE_USER_TRAP_INTERNAL_H

#include "../../include/base/types.h"

struct process;

void trap_user_system_init(void);

i32 trap_prepare_process(struct process *process,
                         vaddr_t entry_address,
                         vaddr_t stack_pointer);

#endif
