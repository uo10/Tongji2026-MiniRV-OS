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

const struct trap_record *trap_last_record(u32 hart_id);

#endif
