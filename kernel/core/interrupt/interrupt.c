#include "interrupt_internal.h"
#include "../../../boot/include/boot_config.h"
#include "../arch/riscv/csr.h"

#define INTERRUPT_PUBLIC \
  __attribute__((section(".text.interrupt.public")))

#define QEMU_PLIC_PRIORITY_BASE 0x0c000000ULL
#define QEMU_PLIC_ENABLE_BASE 0x0c002000ULL
#define QEMU_PLIC_CONTEXT_BASE 0x0c200000ULL
#define QEMU_PLIC_ENABLE_STRIDE 0x80ULL
#define QEMU_PLIC_CONTEXT_STRIDE 0x1000ULL

static volatile u32 interrupt_initialized;
static volatile u32
    interrupt_cpu_initialized[MINIRV_BOOT_MAX_HARTS];
static volatile u64 timer_ticks[MINIRV_BOOT_MAX_HARTS];
static interrupt_source_handler_t
    source_handlers[MINIRV_PLIC_MAX_SOURCE + 1U];

__attribute__((noreturn))
static void interrupt_fail_stop(void)
{
  (void)riscv_interrupt_disable();
  __asm__ volatile("ebreak");

  for (;;) {
    riscv_wait_for_interrupt();
  }
}

static u32 current_hart_id(void)
{
  u64 hart_id = riscv_read_hart_id();

  if (hart_id >= MINIRV_BOOT_MAX_HARTS) {
    interrupt_fail_stop();
  }

  return (u32)hart_id;
}

static void validate_source(u32 source)
{
  if (source == 0 || source > MINIRV_PLIC_MAX_SOURCE) {
    interrupt_fail_stop();
  }
}

static u32 require_current_cpu_initialized(void)
{
  u32 hart_id = current_hart_id();

  if (interrupt_initialized == 0 ||
      interrupt_cpu_initialized[hart_id] == 0) {
    interrupt_fail_stop();
  }

  return hart_id;
}

static u32 supervisor_context(u32 hart_id)
{
  return hart_id * 2U + 1U;
}

static volatile u32 *plic_priority_register(u32 source)
{
  return (volatile u32 *)(vaddr_t)(
      QEMU_PLIC_PRIORITY_BASE + (u64)source * sizeof(u32));
}

static volatile u32 *plic_enable_register(u32 hart_id, u32 source)
{
  u32 context = supervisor_context(hart_id);

  return (volatile u32 *)(vaddr_t)(
      QEMU_PLIC_ENABLE_BASE +
      (u64)context * QEMU_PLIC_ENABLE_STRIDE +
      (u64)(source / 32U) * sizeof(u32));
}

static volatile u32 *plic_threshold_register(u32 hart_id)
{
  u32 context = supervisor_context(hart_id);

  return (volatile u32 *)(vaddr_t)(
      QEMU_PLIC_CONTEXT_BASE +
      (u64)context * QEMU_PLIC_CONTEXT_STRIDE);
}

static volatile u32 *plic_claim_register(u32 hart_id)
{
  return plic_threshold_register(hart_id) + 1;
}

INTERRUPT_PUBLIC
void interrupt_system_init(void)
{
  u32 source;

  if (current_hart_id() != 0 || interrupt_initialized != 0) {
    interrupt_fail_stop();
  }

  for (source = 1; source <= MINIRV_PLIC_MAX_SOURCE; ++source) {
    *plic_priority_register(source) = 1;
  }

  riscv_memory_fence();
  interrupt_initialized = 1;
}

INTERRUPT_PUBLIC
void interrupt_cpu_init(void)
{
  u32 hart_id = current_hart_id();
  u32 word;

  if (interrupt_initialized == 0 ||
      interrupt_cpu_initialized[hart_id] != 0) {
    interrupt_fail_stop();
  }

  for (word = 0;
       word <= MINIRV_PLIC_MAX_SOURCE / 32U;
       ++word) {
    volatile u32 *enable = (volatile u32 *)(vaddr_t)(
        QEMU_PLIC_ENABLE_BASE +
        (u64)supervisor_context(hart_id) *
            QEMU_PLIC_ENABLE_STRIDE +
        (u64)word * sizeof(u32));
    *enable = 0;
  }

  *plic_threshold_register(hart_id) = 0;
  riscv_clear_sie(RISCV_SIE_SSIE | RISCV_SIE_SEIE);
  riscv_clear_sip(RISCV_SIP_SSIP);
  riscv_memory_fence();
  interrupt_cpu_initialized[hart_id] = 1;
}

INTERRUPT_PUBLIC
void interrupt_register_source_handler(
    u32 source,
    interrupt_source_handler_t handler)
{
  u32 hart_id;

  if (current_hart_id() != 0 ||
      interrupt_initialized == 0 ||
      handler == (interrupt_source_handler_t)0) {
    interrupt_fail_stop();
  }

  for (hart_id = 0;
       hart_id < MINIRV_BOOT_MAX_HARTS;
       ++hart_id) {
    if (interrupt_cpu_initialized[hart_id] != 0) {
      interrupt_fail_stop();
    }
  }

  validate_source(source);
  if (source_handlers[source] !=
      (interrupt_source_handler_t)0) {
    interrupt_fail_stop();
  }

  source_handlers[source] = handler;
  riscv_memory_fence();
}

INTERRUPT_PUBLIC
int interrupt_dispatch_source(u32 source)
{
  interrupt_source_handler_t handler;

  (void)require_current_cpu_initialized();
  validate_source(source);
  riscv_memory_fence();
  handler = source_handlers[source];
  if (handler == (interrupt_source_handler_t)0) {
    return 0;
  }

  handler();
  return 1;
}

INTERRUPT_PUBLIC
void interrupt_enable_timer(void)
{
  (void)require_current_cpu_initialized();
  riscv_clear_sip(RISCV_SIP_SSIP);
  riscv_set_sie(RISCV_SIE_SSIE);
}

INTERRUPT_PUBLIC
void interrupt_disable_timer(void)
{
  (void)require_current_cpu_initialized();
  riscv_clear_sie(RISCV_SIE_SSIE);
  riscv_clear_sip(RISCV_SIP_SSIP);
}

INTERRUPT_PUBLIC
void interrupt_enable_external(void)
{
  (void)require_current_cpu_initialized();
  riscv_set_sie(RISCV_SIE_SEIE);
}

INTERRUPT_PUBLIC
void interrupt_disable_external(void)
{
  (void)require_current_cpu_initialized();
  riscv_clear_sie(RISCV_SIE_SEIE);
}

INTERRUPT_PUBLIC
void interrupt_enable_source(u32 source)
{
  volatile u32 *enable;
  u32 mask;

  (void)require_current_cpu_initialized();
  validate_source(source);
  enable = plic_enable_register(current_hart_id(), source);
  mask = 1U << (source % 32U);
  *enable |= mask;
  riscv_memory_fence();
}

INTERRUPT_PUBLIC
void interrupt_disable_source(u32 source)
{
  volatile u32 *enable;
  u32 mask;

  (void)require_current_cpu_initialized();
  validate_source(source);
  enable = plic_enable_register(current_hart_id(), source);
  mask = 1U << (source % 32U);
  *enable &= ~mask;
  riscv_memory_fence();
}

INTERRUPT_PUBLIC
int interrupt_source_is_enabled(u32 source)
{
  volatile u32 *enable;
  u32 mask;

  (void)require_current_cpu_initialized();
  validate_source(source);
  enable = plic_enable_register(current_hart_id(), source);
  mask = 1U << (source % 32U);
  return (*enable & mask) != 0;
}

INTERRUPT_PUBLIC
u32 interrupt_claim(void)
{
  return *plic_claim_register(require_current_cpu_initialized());
}

INTERRUPT_PUBLIC
void interrupt_complete(u32 source)
{
  u32 hart_id = require_current_cpu_initialized();

  validate_source(source);
  *plic_claim_register(hart_id) = source;
  riscv_memory_fence();
}

INTERRUPT_PUBLIC
void interrupt_handle_timer(void)
{
  u32 hart_id = require_current_cpu_initialized();

  riscv_clear_sip(RISCV_SIP_SSIP);
  ++timer_ticks[hart_id];
}

INTERRUPT_PUBLIC
u64 interrupt_timer_ticks(u32 hart_id)
{
  if (hart_id >= MINIRV_BOOT_MAX_HARTS) {
    interrupt_fail_stop();
  }

  if (interrupt_cpu_initialized[hart_id] == 0) {
    interrupt_fail_stop();
  }

  return timer_ticks[hart_id];
}
