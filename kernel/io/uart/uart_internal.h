#ifndef MINIRV_IO_UART_INTERNAL_H
#define MINIRV_IO_UART_INTERNAL_H

#include "../../include/base/types.h"

void uart_enable_receive_interrupt(void);

/*
 * 非阻塞读取一个字符。
 *
 * 返回：
 *   0~255：成功读取字符
 *   -1：当前没有字符
 */
i32 uart_try_get_char(void);

/*
 * UART 中断的设备侧处理函数。
 * 由 A 的中断分发逻辑调用。
 */
void uart_handle_interrupt(void);

#endif