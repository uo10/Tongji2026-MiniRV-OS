#ifndef MINIRV_CORE_SYNC_INTERNAL_H
#define MINIRV_CORE_SYNC_INTERNAL_H

#include "../../include/api/core/sync.h"
#include "../../include/base/types.h"

#define MINIRV_SYNC_NO_OWNER ((i32)-1)
#define MINIRV_SLEEPLOCK_NO_OWNER ((process_id_t)-1)

void sync_cpu_init(void);

void interrupt_push_disable(void);
void interrupt_pop_restore(void);

int interrupt_is_enabled(void);
u32 interrupt_disable_depth(void);
u32 spinlock_held_count(void);

#endif
