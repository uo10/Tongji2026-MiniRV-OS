#include "sync_internal.h"
#include "../../include/api/core/process.h"
#include "../arch/riscv/csr.h"

#define SYNC_PUBLIC __attribute__((section(".text.sync.public")))

__attribute__((noreturn))
static void sleeplock_fail_stop(void)
{
  (void)riscv_interrupt_disable();
  __asm__ volatile("ebreak");

  for (;;) {
    riscv_wait_for_interrupt();
  }
}

static void require_sleeplock_initialized(
    struct sleeplock *lock)
{
  if (lock == (struct sleeplock *)0 ||
      lock->name == (const char *)0 ||
      lock->guard.name != lock->name) {
    sleeplock_fail_stop();
  }
}

static process_id_t require_process_context(void)
{
  process_id_t process_id;

  if (spinlock_held_count() != 0 ||
      interrupt_disable_depth() != 0) {
    sleeplock_fail_stop();
  }

  process_id = process_current_id();
  if (process_id <= 0) {
    sleeplock_fail_stop();
  }

  return process_id;
}

static void validate_sleeplock_state(
    struct sleeplock *lock)
{
  if (spinlock_holding(&lock->guard) == 0 ||
      spinlock_held_count() != 1 ||
      interrupt_disable_depth() != 1 ||
      (lock->locked != 0 && lock->locked != 1) ||
      (lock->locked == 0 &&
       lock->owner_process !=
           MINIRV_SLEEPLOCK_NO_OWNER) ||
      (lock->locked != 0 &&
       lock->owner_process <= 0)) {
    sleeplock_fail_stop();
  }
}

SYNC_PUBLIC
void sleeplock_init(
    struct sleeplock *lock,
    const char *name)
{
  if (lock == (struct sleeplock *)0 ||
      name == (const char *)0) {
    sleeplock_fail_stop();
  }

  spinlock_init(&lock->guard, name);
  lock->name = name;
  lock->locked = 0;
  lock->owner_process =
      MINIRV_SLEEPLOCK_NO_OWNER;
  riscv_memory_fence();
}

SYNC_PUBLIC
void sleeplock_acquire(struct sleeplock *lock)
{
  process_id_t process_id =
      require_process_context();

  require_sleeplock_initialized(lock);
  spinlock_acquire(&lock->guard);
  validate_sleeplock_state(lock);

  if (lock->locked != 0 &&
      lock->owner_process == process_id) {
    sleeplock_fail_stop();
  }

  while (lock->locked != 0) {
    process_sleep(lock, &lock->guard);
    validate_sleeplock_state(lock);
  }

  lock->locked = 1;
  lock->owner_process = process_id;
  spinlock_release(&lock->guard);
}

SYNC_PUBLIC
void sleeplock_release(struct sleeplock *lock)
{
  process_id_t process_id =
      require_process_context();

  require_sleeplock_initialized(lock);
  spinlock_acquire(&lock->guard);
  validate_sleeplock_state(lock);

  if (lock->locked == 0 ||
      lock->owner_process != process_id) {
    sleeplock_fail_stop();
  }

  lock->owner_process =
      MINIRV_SLEEPLOCK_NO_OWNER;
  lock->locked = 0;
  process_wakeup(lock);
  spinlock_release(&lock->guard);
}
