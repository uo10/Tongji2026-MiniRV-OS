#ifndef MOCK_UART_MMIO_H
#define MOCK_UART_MMIO_H

#include "../../../kernel/include/base/types.h"

/*
 * UART MMIO mock。
 *
 * 模拟 NS16550A 寄存器和接收 FIFO。
 *
 * 寄存器布局（偏移）：
 *   0  RHR/THR  读=接收字符  写=发送字符
 *   1  IER      中断使能
 *   3  LCR      线路控制
 *   5  LSR      线路状态 (bit0=DR, bit5=TX_IDLE)
 *
 * 测试流程：
 *   1. mock_uart_reset()              重置状态
 *   2. mock_uart_fill_fifo("abc\n")   预填接收 FIFO
 *   3. 调用 uart_try_get_char() 等    （将通过函数指针走 mock）
 *   4. mock_uart_tx_buffer            验证发送的字符
 */

/* 最多缓存的发送/接收字符数 */
#define MOCK_UART_FIFO_SIZE 256

/* 通过 uart.c 中的函数指针注入的 register mock 实现 */
u8   mock_uart_reg_read(u32 offset);
void mock_uart_reg_write(u32 offset, u8 value);

/* 测试辅助 */
void mock_uart_reset(void);
void mock_uart_fill_fifo(const char *data);
void mock_uart_set_data_ready(int ready);

/* 发送缓冲区（记录所有 uart_write_register(THR, ...) 的输出） */
extern u8    mock_uart_tx_buffer[MOCK_UART_FIFO_SIZE];
extern usize mock_uart_tx_count;

#endif
