#ifndef MINIRV_CORE_SYNC_INTERNAL_H
#define MINIRV_CORE_SYNC_INTERNAL_H

#include "../../include/api/core/sync.h"
#include "../../include/base/types.h"

#define MINIRV_SYNC_NO_OWNER ((u32)~0U)

struct spinlock {
  volatile u32 locked;
  u32 owner_hart;
  const char *name;
};

void sync_cpu_init(void);

void interrupt_push_disable(void);
void interrupt_pop_restore(void);

int interrupt_is_enabled(void);
u32 interrupt_disable_depth(void);
u32 spinlock_held_count(void);

#endif
