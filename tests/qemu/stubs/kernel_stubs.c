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

#include "../../../kernel/include/base/constants.h"
#include "../../../kernel/include/base/error.h"

#define TEST_PAGE_COUNT 8U
#define TEST_PAGE_SIZE 4096U

static _Alignas(TEST_PAGE_SIZE) u8 test_pages[TEST_PAGE_COUNT][TEST_PAGE_SIZE];
static u8 test_page_used[TEST_PAGE_COUNT];
static syscall_handler_t test_syscall_handlers[MINIRV_MAX_SYSCALLS];
static vaddr_t test_syscall_arguments[6];
static struct process_io *test_current_io;

static void stub_zero(void *destination, usize length)
{
    u8 *bytes;
    usize index;

    bytes = (u8 *)destination;
    for (index = 0U; index < length; index++)
    {
        bytes[index] = 0U;
    }
}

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

struct process_io *process_current_io(void)
{
    return test_current_io;
}

void test_process_set_io(struct process_io *io)
{
    test_current_io = io;
}

void *page_alloc(void)
{
    u32 index;

    for (index = 0U; index < TEST_PAGE_COUNT; index++)
    {
        if (test_page_used[index] == 0U)
        {
            test_page_used[index] = 1U;
            stub_zero(test_pages[index], TEST_PAGE_SIZE);
            return test_pages[index];
        }
    }
    return 0;
}

void page_free(void *page)
{
    u32 index;

    for (index = 0U; index < TEST_PAGE_COUNT; index++)
    {
        if (page == test_pages[index])
        {
            test_page_used[index] = 0U;
            return;
        }
    }
}

/* ---- usercopy ---- */

i32 copy_to_user(struct address_space *space, vaddr_t user_dst,
                 const void *kernel_src, usize length)
{
    u8 *destination;
    const u8 *source;
    usize index;

    (void)space;
    if (user_dst == 0U)
    {
        return MINIRV_EFAULT;
    }
    destination = (u8 *)user_dst;
    source = (const u8 *)kernel_src;
    for (index = 0U; index < length; index++)
    {
        destination[index] = source[index];
    }
    return MINIRV_OK;
}

i32 copy_from_user(struct address_space *space, void *kernel_dst,
                   vaddr_t user_src, usize length)
{
    u8 *destination;
    const u8 *source;
    usize index;

    (void)space;
    if (user_src == 0U)
    {
        return MINIRV_EFAULT;
    }
    destination = (u8 *)kernel_dst;
    source = (const u8 *)user_src;
    for (index = 0U; index < length; index++)
    {
        destination[index] = source[index];
    }
    return MINIRV_OK;
}

/* ---- syscall registry and argument bridge ---- */

void test_syscall_reset(void)
{
    stub_zero(test_syscall_handlers, sizeof(test_syscall_handlers));
    stub_zero(test_syscall_arguments, sizeof(test_syscall_arguments));
}

void test_syscall_set_i32(i32 index, i32 value)
{
    if (index >= 0 && index < 6)
    {
        test_syscall_arguments[index] = (vaddr_t)(i64)value;
    }
}

void test_syscall_set_address(i32 index, vaddr_t value)
{
    if (index >= 0 && index < 6)
    {
        test_syscall_arguments[index] = value;
    }
}

i64 test_syscall_invoke(u32 identifier)
{
    if (
        identifier >= MINIRV_MAX_SYSCALLS ||
        test_syscall_handlers[identifier] == 0)
    {
        return MINIRV_ENOSYS;
    }
    return test_syscall_handlers[identifier]();
}

i32 syscall_register(u32 identifier, syscall_handler_t handler)
{
    if (identifier >= MINIRV_MAX_SYSCALLS || handler == 0)
    {
        return MINIRV_EINVAL;
    }
    test_syscall_handlers[identifier] = handler;
    return MINIRV_OK;
}

i32 syscall_get_i32(i32 index, i32 *value)
{
    if (index < 0 || index >= 6 || value == 0)
    {
        return MINIRV_EINVAL;
    }
    *value = (i32)test_syscall_arguments[index];
    return MINIRV_OK;
}

i32 syscall_get_address(i32 index, vaddr_t *value)
{
    if (index < 0 || index >= 6 || value == 0)
    {
        return MINIRV_EINVAL;
    }
    *value = test_syscall_arguments[index];
    return MINIRV_OK;
}

i32 syscall_get_string(
    i32 index,
    char *buffer,
    usize maximum_length)
{
    const char *source;
    usize offset;

    if (
        index < 0 || index >= 6 || buffer == 0 ||
        maximum_length == 0U)
    {
        return MINIRV_EINVAL;
    }
    source = (const char *)test_syscall_arguments[index];
    if (source == 0)
    {
        return MINIRV_EFAULT;
    }
    for (offset = 0U; offset < maximum_length; offset++)
    {
        buffer[offset] = source[offset];
        if (buffer[offset] == '\0')
        {
            return MINIRV_OK;
        }
    }
    return MINIRV_ENAMETOOLONG;
}
