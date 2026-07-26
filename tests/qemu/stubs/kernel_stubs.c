/*
 * kernel_stubs.c — QEMU 测试内核桩实现
 *
 * 提供 spinlock / process / usercopy 的最小实现以通过链接。
 *
 * 所有函数为单 hart（hart 0）安全：
 *   - spinlock 为空操作（无并发）
 *   - process_sleep 不睡眠（测试路径不使用阻塞读）
 *   - process_wakeup 为空操作
 *   - usercopy 为 memcpy（测试路径不使用）
 *
 * 这些桩不适用于多核或真实中断环境。
 */

#include "kernel_stubs.h"

/* ---- spinlock ---- */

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

/* ---- process ---- */

void process_sleep(void *channel, struct spinlock *lock)
{
    (void)channel;
    /*
     * 最小实现：释放锁后立即重新获取。
     * 测试路径不使用阻塞 console_read()。
     */
    spinlock_release(lock);
    spinlock_acquire(lock);
}

void process_wakeup(void *channel)
{
    (void)channel;
    /* 测试路径仅验证输出标记，不需要真实唤醒 */
}

struct address_space *process_current_address_space(void)
{
    /* 返回非 NULL，避免 console_read/write 提前返回 -EFAULT */
    return (struct address_space *)1;
}

/* ---- usercopy ---- */

i32 copy_to_user(struct address_space *space, vaddr_t user_dst,
                 const void *kernel_src, usize length)
{
    (void)space;
    (void)user_dst;
    (void)kernel_src;
    (void)length;
    /*
	 * 测试路径不使用 console_read() → copy_to_user 路径。
	 * 仅用于通过链接。
	 */
    return 0;
}

i32 copy_from_user(struct address_space *space, void *kernel_dst,
                   vaddr_t user_src, usize length)
{
    (void)space;
    (void)kernel_dst;
    (void)user_src;
    (void)length;
    return 0;
}
