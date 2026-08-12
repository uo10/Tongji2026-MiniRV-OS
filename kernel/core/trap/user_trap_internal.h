#ifndef MINIRV_CORE_USER_TRAP_INTERNAL_H
#define MINIRV_CORE_USER_TRAP_INTERNAL_H

#include "../../include/base/types.h"

struct address_space;
struct process;

void trap_user_system_init(void);

i32 trap_prepare_process(struct process *process,
                         vaddr_t entry_address,
                         vaddr_t stack_pointer);

i32 trap_clone_process(struct process *source,
                       struct process *destination);

i32 trap_exec_process(
    struct process *process,
    struct address_space *new_space,
    vaddr_t entry_address,
    vaddr_t stack_pointer,
    u32 argument_count,
    vaddr_t argument_vector,
    struct address_space **replaced_space);

i32 trap_prepare_current_process(
    struct process *process,
    struct address_space *new_space,
    vaddr_t entry_address,
    vaddr_t stack_pointer,
    u32 argument_count,
    vaddr_t argument_vector,
    struct address_space **replaced_space);

__attribute__((noreturn))
void trap_enter_user_process(void *argument);

#endif
