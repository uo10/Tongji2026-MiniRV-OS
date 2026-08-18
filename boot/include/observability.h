#ifndef MINIRV_BOOT_OBSERVABILITY_H
#define MINIRV_BOOT_OBSERVABILITY_H

#include "../../kernel/include/base/types.h"
#include "boot_config.h"

extern volatile u8 boot_hart_online[MINIRV_BOOT_MAX_HARTS];

void boot_observability_system_init(void);
void boot_observability_emit_stage(const char *stage);
void boot_observability_poll_system(void);
void boot_observability_emit_syscall(
    u64 syscall_id,
    int completed,
    i64 return_value);

#endif
