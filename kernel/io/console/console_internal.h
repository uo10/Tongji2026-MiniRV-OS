#ifndef MINIRV_IO_CONSOLE_INTERNAL_H
#define MINIRV_IO_CONSOLE_INTERNAL_H

#include "../../include/api/core/sync.h"
#include "../../include/base/constants.h"
#include "../../include/base/types.h"

/*
 * console_state:
 *   控制台输入环形缓冲区及其编辑状态。
 *
 *   read_index:   下一个交给读取进程的字符位置。
 *   write_index:  已提交、可被读取进程读取的位置。
 *   edit_index:   用户当前正在编辑的位置。
 */
struct console_state {
    struct spinlock lock;
    u8 input[MINIRV_CONSOLE_INPUT_SIZE];
    u64 read_index;
    u64 write_index;
    u64 edit_index;
};

/*
 * 由 UART 中断处理路径调用，将接收到的字符送入控制台输入缓冲区。
 * 由 console.c 实现。
 */
void console_receive_char(i32 character);

/*
 * 非阻塞从控制台环形缓冲区读取数据到内核缓冲区。
 * 不涉及用户空间复制，不调用 process_sleep。
 *
 * 返回：
 *   读到的字节数（可能为 0，表示无可用数据）。
 *   遇到 '\n' 时立即停止，'\n' 包含在返回数据中且包含在计数内。
 *
 * 内部自旋锁保护，调用方无需持锁。
 */
usize console_read_kernel(u8 *buf, usize len);

/*
 * 非阻塞尝试从控制台环形缓冲区读取数据到内核缓冲区。
 *
 * 与 console_read_kernel 相同的读取语义，但返回值使用 isize：
 *   > 0：读到的字节数
 *   == 0：length == 0
 *   -MINIRV_EAGAIN：当前无已提交数据
 *
 * 不访问用户地址，不调用 copy_to_user，不调用 process_sleep。
 * 保持正常 Console 索引语义。
 *
 * 内部自旋锁保护，调用方无需持锁。
 */
isize console_try_read_kernel(u8 *buffer, usize length);

/* 文件对象层使用的阻塞内核缓冲区接口。 */
isize console_read_kernel_blocking(void *buffer, usize length);
isize console_write_kernel(const void *buffer, usize length);

#ifdef MINIRV_TEST
/*
 * 测试辅助：只读访问控制台状态，用于验证内部状态。
 * 仅在 MINIRV_TEST 下可用。
 */
usize console_test_read_index(void);
usize console_test_write_index(void);
usize console_test_edit_index(void);
#endif

#endif
