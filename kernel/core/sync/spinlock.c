#include "sync_internal.h"
#include "../../../boot/include/boot_config.h"
#include "../arch/riscv/csr.h"

#define SYNC_PUBLIC __attribute__((section(".text.sync.public")))

struct cpu_sync_state {
  u32 initialized;
  u32 interrupt_depth;
  u32 interrupt_was_enabled;
  u32 held_spinlocks;
};

static struct cpu_sync_state
    cpu_sync_states[MINIRV_BOOT_MAX_HARTS];

__attribute__((noreturn))
static void sync_fail_stop(void)
{
  (void)riscv_interrupt_disable();
  __asm__ volatile("ebreak");

  for (;;) {
    riscv_wait_for_interrupt();
  }
}

static struct cpu_sync_state *current_cpu_state(void)
{
  u64 hart_id = riscv_read_hart_id();
  struct cpu_sync_state *state;

  if (hart_id >= MINIRV_BOOT_MAX_HARTS) {
    sync_fail_stop();
  }

  state = &cpu_sync_states[hart_id];
  if (state->initialized == 0) {
    sync_fail_stop();
  }

  return state;
}

static u32 atomic_lock_exchange(volatile u32 *address, u32 value)
{
  u32 previous;

  __asm__ volatile(
      "amoswap.w.aq %0, %2, (%1)"
      : "=r"(previous)
      : "r"(address), "r"(value)
      : "memory");

  return previous;
}

static void atomic_lock_clear(volatile u32 *address)
{
  __asm__ volatile(
      "amoswap.w.rl zero, zero, (%0)"
      :
      : "r"(address)
      : "memory");
}

void sync_cpu_init(void)
{
  u64 hart_id = riscv_read_hart_id();
  struct cpu_sync_state *state;

  if (hart_id >= MINIRV_BOOT_MAX_HARTS) {
    sync_fail_stop();
  }

  state = &cpu_sync_states[hart_id];
  if (state->initialized != 0) {
    sync_fail_stop();
  }

  (void)riscv_interrupt_disable();
  state->interrupt_depth = 0;
  state->interrupt_was_enabled = 0;
  state->held_spinlocks = 0;
  riscv_memory_fence();
  state->initialized = 1;
}

void interrupt_push_disable(void)
{
  u64 previous_status = riscv_interrupt_disable();
  struct cpu_sync_state *state = current_cpu_state();

  if (state->interrupt_depth == 0) {
    state->interrupt_was_enabled =
        (previous_status & RISCV_SSTATUS_SIE) != 0;
  }

  if (state->interrupt_depth == (u32)~0U) {
    sync_fail_stop();
  }

  ++state->interrupt_depth;
}

void interrupt_pop_restore(void)
{
  struct cpu_sync_state *state = current_cpu_state();
  u32 restore_interrupts;

  if (interrupt_is_enabled() != 0 ||
      state->interrupt_depth == 0) {
    sync_fail_stop();
  }

  --state->interrupt_depth;
  restore_interrupts =
      state->interrupt_depth == 0 &&
      state->interrupt_was_enabled != 0;

  if (state->interrupt_depth == 0) {
    state->interrupt_was_enabled = 0;
  }

  if (restore_interrupts != 0) {
    riscv_interrupt_enable();
  }
}

int interrupt_is_enabled(void)
{
  return (riscv_read_sstatus() & RISCV_SSTATUS_SIE) != 0;
}

u32 interrupt_disable_depth(void)
{
  return current_cpu_state()->interrupt_depth;
}

u32 spinlock_held_count(void)
{
  return current_cpu_state()->held_spinlocks;
}

SYNC_PUBLIC
void spinlock_init(struct spinlock *lock, const char *name)
{
  if (lock == (struct spinlock *)0) {
    sync_fail_stop();
  }

  lock->locked = 0;
  lock->name = name;
  lock->owner_cpu = MINIRV_SYNC_NO_OWNER;
  riscv_memory_fence();
}

SYNC_PUBLIC
int spinlock_holding(struct spinlock *lock)
{
  u32 hart_id;

  if (lock == (struct spinlock *)0) {
    sync_fail_stop();
  }

  hart_id = (u32)riscv_read_hart_id();
  return lock->locked != 0 &&
         lock->owner_cpu == (i32)hart_id;
}

SYNC_PUBLIC
void spinlock_acquire(struct spinlock *lock)
{
  struct cpu_sync_state *state;
  u32 locked = 1;

  if (lock == (struct spinlock *)0) {
    sync_fail_stop();
  }

  interrupt_push_disable();

  if (spinlock_holding(lock) != 0) {
    sync_fail_stop();
  }

  while (atomic_lock_exchange(&lock->locked, locked) != 0) {
    __asm__ volatile("nop");
  }

  state = current_cpu_state();
  lock->owner_cpu =
      (i32)riscv_read_hart_id();

  if (state->held_spinlocks == (u32)~0U) {
    sync_fail_stop();
  }

  ++state->held_spinlocks;
}

SYNC_PUBLIC
void spinlock_release(struct spinlock *lock)
{
  struct cpu_sync_state *state;

  if (lock == (struct spinlock *)0 ||
      spinlock_holding(lock) == 0) {
    sync_fail_stop();
  }

  state = current_cpu_state();
  if (state->held_spinlocks == 0) {
    sync_fail_stop();
  }

  lock->owner_cpu = MINIRV_SYNC_NO_OWNER;
  --state->held_spinlocks;
  atomic_lock_clear(&lock->locked);
  interrupt_pop_restore();
}
