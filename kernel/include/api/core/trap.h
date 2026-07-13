#ifndef MINIRV_CORE_TRAP_H
#define MINIRV_CORE_TRAP_H

void trap_system_init(void);
void trap_cpu_init(void);

void trap_handle_user(void);
void trap_handle_kernel(void);
void trap_return_to_user(void);

#endif

