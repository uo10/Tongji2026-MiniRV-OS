#ifndef MINIRV_IO_UART_INTERNAL_H
#define MINIRV_IO_UART_INTERNAL_H

#include "../../include/base/types.h"

/*
 * UART 寄存器访问函数指针类型。
 * 仅在 MINIRV_TEST 下由 Host 测试使用；正式内核走直接 MMIO。
 */
#ifdef MINIRV_TEST
typedef u8  (*uart_reg_read_fn)(u32 offset);
typedef void (*uart_reg_write_fn)(u32 offset, u8 value);

extern uart_reg_read_fn  test_uart_read;
extern uart_reg_write_fn test_uart_write;
#endif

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