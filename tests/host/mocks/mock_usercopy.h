#ifndef MOCK_USERCOPY_H
#define MOCK_USERCOPY_H

#include "../../../kernel/include/base/types.h"

struct address_space {
    int dummy;
};

/*
 * copy_to_user / copy_from_user mock。
 *
 * mock_usercopy_mode 控制返回值：
 *   0 — 成功（对内核源和目标执行 memcpy）
 *   负值 — 返回该错误码
 *
 * 对于 copy_to_user，测试可通过 mock_usercopy_read_buffer
 * 读取"写入用户空间"的数据来验证控制台输出内容。
 */

extern int   mock_usercopy_mode;
extern int   mock_copy_to_user_mode;
extern u8    mock_usercopy_buffer[256];
extern usize mock_usercopy_written;

void mock_usercopy_reset(void);

#endif
