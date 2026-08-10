#ifndef MINIRV_CORE_SYNC_H
#define MINIRV_CORE_SYNC_H

#include "../../base/types.h"

/*
 * 锁对象由调用方提供存储、由 A 的同步模块实现其行为。
 *
 * 结构布局属于 A/B 公共 ABI；B 可以嵌入或传递锁对象，但不得直接读取或
 * 修改字段。owner 字段只用于 A 的持锁检查，-1 表示当前没有所有者。
 */
struct spinlock {
  volatile u32 locked;
  const char *name;
  i32 owner_cpu;
};

struct sleeplock {
  struct spinlock guard;
  const char *name;
  i32 locked;
  process_id_t owner_process;
};

void spinlock_init(struct spinlock *lock, const char *name);
void spinlock_acquire(struct spinlock *lock);
void spinlock_release(struct spinlock *lock);
int spinlock_holding(struct spinlock *lock);

void sleeplock_init(struct sleeplock *lock, const char *name);
void sleeplock_acquire(struct sleeplock *lock);
void sleeplock_release(struct sleeplock *lock);

#endif
