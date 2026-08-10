#ifndef MINIRV_CORE_TRAP_INTERNAL_H
#define MINIRV_CORE_TRAP_INTERNAL_H

#include "../../include/base/types.h"

struct trap_record {
  u64 cause;
  vaddr_t exception_pc;
  vaddr_t trap_value;
  u64 status;
};

void kernel_trap_vector(void);

__attribute__((noreturn))
void trap_fail_stop(void);
void trap_require_system_initialized(void);
u32 trap_current_cpu_id(void);
const struct trap_record *trap_capture_current(void);
int trap_dispatch_supervisor_interrupt(u64 cause);

const struct trap_record *trap_last_record(u32 hart_id);

#endif
