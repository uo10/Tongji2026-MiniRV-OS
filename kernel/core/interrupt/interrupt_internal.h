#ifndef MINIRV_CORE_INTERRUPT_INTERNAL_H
#define MINIRV_CORE_INTERRUPT_INTERNAL_H

#include "../../include/base/types.h"

#define MINIRV_PLIC_MAX_SOURCE 95U
#define MINIRV_PLIC_SOURCE_VIRTIO 1U
#define MINIRV_PLIC_SOURCE_UART 10U

typedef void (*interrupt_source_handler_t)(void);

void interrupt_system_init(void);
void interrupt_cpu_init(void);

void interrupt_register_source_handler(
    u32 source,
    interrupt_source_handler_t handler);
int interrupt_dispatch_source(u32 source);

void interrupt_enable_timer(void);
void interrupt_disable_timer(void);
void interrupt_enable_external(void);
void interrupt_disable_external(void);

void interrupt_enable_source(u32 source);
void interrupt_disable_source(u32 source);
int interrupt_source_is_enabled(u32 source);

u32 interrupt_claim(void);
void interrupt_complete(u32 source);

void interrupt_handle_timer(void);
u64 interrupt_timer_ticks(u32 hart_id);

#endif
