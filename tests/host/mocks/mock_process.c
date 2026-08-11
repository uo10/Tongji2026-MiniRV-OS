#include "mock_process.h"
#include "mock_spinlock.h"
#include "mock_usercopy.h"
#include "../../../kernel/include/base/types.h"

int mock_process_sleep_call_count  = 0;
int mock_process_wakeup_call_count = 0;
static struct process_io *mock_current_io;

void mock_process_reset(void)
{
    mock_process_sleep_call_count  = 0;
    mock_process_wakeup_call_count = 0;
    mock_current_io = 0;
}

void mock_process_set_io(struct process_io *io)
{
    mock_current_io = io;
}

struct process_io *process_current_io(void)
{
    return mock_current_io;
}

/*
 * 生产代码中 process_sleep 的 mock 实现。
 *
 * 不真正睡眠——这对 Host 单线程测试是安全的，因为
 * 在测试模式下数据已预填到缓冲区，无需等待。
 *
 * 调用方需持有 lock，本函数原子地释放锁并记录调用。
 * 在 mock 中我们立即重新获取锁（空操作），然后返回。
 */
void process_sleep(void *channel, struct spinlock *lock)
{
    (void)channel;
    mock_process_sleep_call_count++;
    spinlock_release(lock);
    spinlock_acquire(lock);
}

/*
 * process_wakeup mock。
 * 记录被唤醒的次数。
 */
void process_wakeup(void *channel)
{
    (void)channel;
    mock_process_wakeup_call_count++;
}

/*
 * process_current_address_space mock。
 * 返回 mock 地址空间的指针，始终非 NULL，
 * 保证 console_read / console_write 不会提前返回 -EFAULT。
 */
static struct address_space mock_address_space;

struct address_space *process_current_address_space(void)
{
    return &mock_address_space;
}
