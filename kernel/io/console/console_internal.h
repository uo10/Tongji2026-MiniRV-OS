#ifndef MINIRV_IO_CONSOLE_INTERNAL_H
#define MINIRV_IO_CONSOLE_INTERNAL_H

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

#endif
