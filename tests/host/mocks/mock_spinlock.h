#ifndef MOCK_SPINLOCK_H
#define MOCK_SPINLOCK_H

#include "../../../kernel/include/api/core/sync.h"

void spinlock_init(struct spinlock *lock, const char *name);
void spinlock_acquire(struct spinlock *lock);
void spinlock_release(struct spinlock *lock);
int spinlock_holding(struct spinlock *lock);
void sleeplock_init(struct sleeplock *lock, const char *name);
void sleeplock_acquire(struct sleeplock *lock);
void sleeplock_release(struct sleeplock *lock);

#endif
