#include "mock_spinlock.h"

struct spinlock;

void spinlock_init(struct spinlock *lock, const char *name)
{
    (void)lock;
    (void)name;
}

void spinlock_acquire(struct spinlock *lock)
{
    (void)lock;
}

void spinlock_release(struct spinlock *lock)
{
    (void)lock;
}

int spinlock_holding(struct spinlock *lock)
{
    (void)lock;
    return 1;
}
