#ifndef MOCK_PROCESS_H
#define MOCK_PROCESS_H

#include "../../../kernel/include/base/types.h"

struct spinlock;
struct process_io;

/*
 * process_sleep / process_wakeup mock。
 *
 * mock_process_sleep 不真正睡眠，只记录调用次数并释放/重新持有锁。
 * mock_process_wakeup 记录唤醒次数。
 *
 * 测试使用 mock_process_sleep_call_count 验证阻塞路径是否被触发。
 * 使用 mock_process_wakeup_call_count 验证 wakeup 是否被调用。
 */

extern int mock_process_sleep_call_count;
extern int mock_process_wakeup_call_count;

void mock_process_reset(void);
void mock_process_set_io(struct process_io *io);

#endif
