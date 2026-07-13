#ifndef MOCK_SPINLOCK_H
#define MOCK_SPINLOCK_H

/*
 * 自旋锁 mock。
 *
 * 当前测试全部运行在单线程 Host 环境中，锁为空操作。
 * 这样做不能验证并发安全——如需验证锁语义，需要在 QEMU 多核环境下测试。
 */
struct spinlock {
    int dummy;
};

void spinlock_init(struct spinlock *lock, const char *name);
void spinlock_acquire(struct spinlock *lock);
void spinlock_release(struct spinlock *lock);
int spinlock_holding(struct spinlock *lock);

#endif
