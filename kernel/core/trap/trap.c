#include "trap_internal.h"
#include "../../../boot/include/boot_config.h"
#include "../../include/api/core/trap.h"
#include "../arch/riscv/csr.h"
#include "../interrupt/interrupt_internal.h"

#define TRAP_PUBLIC __attribute__((section(".text.trap.public")))

static volatile u32 trap_initialized;
static volatile u32 trap_cpu_initialized[MINIRV_BOOT_MAX_HARTS];
static struct trap_record trap_records[MINIRV_BOOT_MAX_HARTS];

__attribute__((noreturn))
void trap_fail_stop(void)
{
  (void)riscv_interrupt_disable();
  riscv_clear_sie(RISCV_SIE_SSIE | RISCV_SIE_SEIE);

  for (;;) {
    riscv_wait_for_interrupt();
  }
}

u32 trap_current_cpu_id(void)
{
  u64 hart_id = riscv_read_hart_id();

  if (hart_id >= MINIRV_BOOT_MAX_HARTS) {
    trap_fail_stop();
  }

  return (u32)hart_id;
}

static u32 require_current_cpu_initialized(void)
{
  u32 hart_id = trap_current_cpu_id();

  if (trap_initialized == 0 ||
      trap_cpu_initialized[hart_id] == 0) {
    trap_fail_stop();
  }

  return hart_id;
}

void trap_require_system_initialized(void)
{
  if (trap_initialized == 0) {
    trap_fail_stop();
  }
}

static void capture_trap_record(u32 hart_id)
{
  trap_records[hart_id].cause = riscv_read_scause();
  trap_records[hart_id].exception_pc = riscv_read_sepc();
  trap_records[hart_id].trap_value = riscv_read_stval();
  trap_records[hart_id].status = riscv_read_sstatus();
}

const struct trap_record *trap_capture_current(void)
{
  u32 hart_id = require_current_cpu_initialized();

  capture_trap_record(hart_id);
  return &trap_records[hart_id];
}

int trap_dispatch_supervisor_interrupt(u64 cause)
{
  if (cause ==
      (RISCV_SCAUSE_INTERRUPT |
       RISCV_SCAUSE_SUPERVISOR_SOFTWARE)) {
    interrupt_handle_timer();
    return 1;
  }

  if (cause ==
      (RISCV_SCAUSE_INTERRUPT |
       RISCV_SCAUSE_SUPERVISOR_EXTERNAL)) {
    u32 source = interrupt_claim();

    if (source != 0) {
      int handled = interrupt_dispatch_source(source);

      interrupt_complete(source);
      if (handled == 0) {
        trap_fail_stop();
      }
    }

    return 1;
  }

  return 0;
}

TRAP_PUBLIC
void trap_system_init(void)
{
  if (trap_current_cpu_id() != 0 ||
      trap_initialized != 0) {
    trap_fail_stop();
  }

  riscv_memory_fence();
  trap_initialized = 1;
}

TRAP_PUBLIC
void trap_cpu_init(void)
{
  u32 hart_id = trap_current_cpu_id();

  if (trap_initialized == 0 ||
      trap_cpu_initialized[hart_id] != 0) {
    trap_fail_stop();
  }

  (void)riscv_interrupt_disable();
  riscv_write_stvec((vaddr_t)kernel_trap_vector);
  trap_cpu_initialized[hart_id] = 1;
  riscv_memory_fence();
  interrupt_enable_timer();
  riscv_interrupt_enable();
}

TRAP_PUBLIC
void trap_handle_kernel(void)
{
  const struct trap_record *record =
      trap_capture_current();

  if ((record->status & RISCV_SSTATUS_SPP) == 0) {
    trap_fail_stop();
  }

  if (trap_dispatch_supervisor_interrupt(record->cause) != 0) {
    return;
  }

  trap_fail_stop();
}

const struct trap_record *trap_last_record(u32 hart_id)
{
  if (hart_id >= MINIRV_BOOT_MAX_HARTS ||
      trap_cpu_initialized[hart_id] == 0) {
    trap_fail_stop();
  }

  return &trap_records[hart_id];
}
