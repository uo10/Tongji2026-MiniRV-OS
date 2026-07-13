#include "mock_uart_mmio.h"
#include <string.h>

/*
 * 寄存器偏移常量（与 uart.c 保持一致）
 */
#define UART_RHR  0
#define UART_THR  0
#define UART_IER  1
#define UART_FCR  2
#define UART_LCR  3
#define UART_LSR  5
#define UART_LSR_DATA_READY 0x01
#define UART_LSR_TX_IDLE    0x20

/* ---- mock 内部状态 ---- */
static u8    rx_fifo[MOCK_UART_FIFO_SIZE];
static usize rx_head      = 0;  /* 下一个待读取的字符索引 */
static usize rx_tail      = 0;  /* 已填充的字符数 */
static int   data_ready   = 0;
static u8    ier_shadow   = 0;

u8    mock_uart_tx_buffer[MOCK_UART_FIFO_SIZE];
usize mock_uart_tx_count  = 0;

void mock_uart_reset(void)
{
    rx_head   = 0;
    rx_tail   = 0;
    data_ready = 0;
    ier_shadow = 0;
    memset(rx_fifo, 0, sizeof(rx_fifo));
    memset(mock_uart_tx_buffer, 0, sizeof(mock_uart_tx_buffer));
    mock_uart_tx_count = 0;
}

void mock_uart_fill_fifo(const char *data)
{
    usize len = strlen(data);
    for (usize i = 0; i < len && rx_tail < MOCK_UART_FIFO_SIZE; i++) {
        rx_fifo[rx_tail++] = (u8)data[i];
    }
    if (rx_head < rx_tail) {
        data_ready = 1;
    }
}

void mock_uart_set_data_ready(int ready)
{
    data_ready = ready;
}

/*
 * mock_uart_reg_read：模拟 UART 寄存器读取。
 * 由 test_uart_read 函数指针调用。
 */
u8 mock_uart_reg_read(u32 offset)
{
    switch (offset) {
    case UART_RHR:
        if (rx_head < rx_tail) {
            u8 ch = rx_fifo[rx_head++];
            if (rx_head >= rx_tail) {
                data_ready = 0;
            }
            return ch;
        }
        return 0;

    case UART_LSR: {
        u8 lsr = UART_LSR_TX_IDLE;  /* TX 始终空闲 */
        if (data_ready) {
            lsr |= UART_LSR_DATA_READY;
        }
        return lsr;
    }

    case UART_IER:
        return ier_shadow;

    default:
        return 0;
    }
}

/*
 * mock_uart_reg_write：模拟 UART 寄存器写入。
 * 由 test_uart_write 函数指针调用。
 */
void mock_uart_reg_write(u32 offset, u8 value)
{
    switch (offset) {
    case UART_THR:
        if (mock_uart_tx_count < MOCK_UART_FIFO_SIZE) {
            mock_uart_tx_buffer[mock_uart_tx_count++] = value;
        }
        break;

    case UART_IER:
        ier_shadow = value;
        break;

    case UART_LCR:
    case UART_FCR:
        /* 配置寄存器，mock 中忽略 */
        break;

    default:
        break;
    }
}
