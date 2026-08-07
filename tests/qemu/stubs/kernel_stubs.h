#ifndef MINIRV_QEMU_STUBS_H
#define MINIRV_QEMU_STUBS_H

/*
 * QEMU 测试内核桩实现。
 *
 * 提供成员 A 尚未实现的 struct 定义和函数桩，
 * 仅用于 MINIRV_CONSOLE_POLL_TEST 测试内核的编译和链接。
 * 不替代正式 kernel/core/ 实现。
 *
 * 所有函数为单 hart 空操作或最小实现。
 */

#include "../../../kernel/include/base/types.h"
#include "../../../kernel/include/api/core/sync.h"
#include "../../../kernel/include/api/core/syscall.h"

struct process_io;

/* ---- 类型定义（过渡性，A 完成后移除） ---- */
struct address_space { int __stub; };

/* ---- spinlock (单 hart 空操作) ---- */
void spinlock_init(struct spinlock *lock, const char *name);
void spinlock_acquire(struct spinlock *lock);
void spinlock_release(struct spinlock *lock);
int  spinlock_holding(struct spinlock *lock);
void sleeplock_init(struct sleeplock *lock, const char *name);
void sleeplock_acquire(struct sleeplock *lock);
void sleeplock_release(struct sleeplock *lock);

/* ---- process stubs ---- */
void process_sleep(void *channel, struct spinlock *lock);
void process_wakeup(void *channel);
struct address_space *process_current_address_space(void);
struct process_io *process_current_io(void);

/* ---- syscall test bridge ---- */
void test_syscall_reset(void);
void test_syscall_set_i32(i32 index, i32 value);
void test_syscall_set_address(i32 index, vaddr_t value);
i64 test_syscall_invoke(u32 identifier);
void test_process_set_io(struct process_io *io);

/* ---- page allocator stubs ---- */
void *page_alloc(void);
void page_free(void *page);

/* ---- usercopy stubs (poll 测试路径不调用) ---- */
i32 copy_to_user(struct address_space *space, vaddr_t user_dst,
                 const void *kernel_src, usize length);
i32 copy_from_user(struct address_space *space, void *kernel_dst,
                   vaddr_t user_src, usize length);

#endif
