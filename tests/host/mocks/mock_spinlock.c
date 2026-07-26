#include "mock_spinlock.h"

void spinlock_init(struct spinlock *lock, const char *name)
{
    lock->locked = 0U;
    lock->name = name;
    lock->owner_cpu = -1;
}

void spinlock_acquire(struct spinlock *lock)
{
    lock->locked = 1U;
    lock->owner_cpu = 0;
}

void spinlock_release(struct spinlock *lock)
{
    lock->owner_cpu = -1;
    lock->locked = 0U;
}

int spinlock_holding(struct spinlock *lock)
{
    return lock->locked != 0U;
}

void sleeplock_init(struct sleeplock *lock, const char *name)
{
    spinlock_init(&lock->guard, name);
    lock->name = name;
    lock->locked = 0;
    lock->owner_process = -1;
}

void sleeplock_acquire(struct sleeplock *lock)
{
    lock->locked = 1;
    lock->owner_process = 1;
}

void sleeplock_release(struct sleeplock *lock)
{
    lock->owner_process = -1;
    lock->locked = 0;
}
