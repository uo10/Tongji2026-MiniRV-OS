#include "../../include/api/io/console.h"
#include "../../include/base/types.h"
#include "../console/console_internal.h"
#include "uart_internal.h"

#define UART0_BASE 0x10000000UL

#define UART_RHR 0
#define UART_THR 0
#define UART_IER 1
#define UART_FCR 2
#define UART_LCR 3
#define UART_LSR 5

#define UART_LSR_DATA_READY 0x01
#define UART_LSR_TX_IDLE    0x20

#define UART_IER_RX_ENABLE  0x01

/*
 * 寄存器访问层。
 *
 * 正式内核构建（MINIRV_TEST 未定义）直接通过 MMIO 访问 UART 硬件寄存器。
 *
 * 当定义 MINIRV_TEST 时，寄存器读写通过函数指针间接访问，
 * 允许 Host 单元测试注入 mock 后端，无需真实硬件或 QEMU。
 * 函数指针在测试入口设置，测试结束后恢复，不影响正式内核性能。
 */
#ifdef MINIRV_TEST

uart_reg_read_fn  test_uart_read  = 0;
uart_reg_write_fn test_uart_write = 0;

static u8 uart_read_register(u32 offset)
{
    if (test_uart_read) {
        return test_uart_read(offset);
    }
    return 0xFF;
}

static void uart_write_register(u32 offset, u8 value)
{
    if (test_uart_write) {
        test_uart_write(offset, value);
    }
}

#else

static volatile u8 *uart_register(u32 offset)
{
    return (volatile u8 *)(UART0_BASE + offset);
}

static u8 uart_read_register(u32 offset)
{
    return *uart_register(offset);
}

static void uart_write_register(u32 offset, u8 value)
{
    *uart_register(offset) = value;
}

#endif

void uart_init_early(void)
{
    /* 先关闭 UART 中断。 */
    uart_write_register(UART_IER, 0x00);

    /*
     * 设置 8 位字符。
     * 如果你们需要完整配置波特率，可以设置 DLAB 和 divisor；
     * QEMU 中通常可以先使用较简单配置。
     */
    uart_write_register(UART_LCR, 0x03);

    /* 启用并清空 FIFO。 */
    uart_write_register(UART_FCR, 0x07);
}

void uart_put_char(i32 character)
{
    if (character == '\n') {
        uart_put_char('\r');
    }

    while ((uart_read_register(UART_LSR) & UART_LSR_TX_IDLE) == 0) {
    }

    uart_write_register(UART_THR, (u8)character);
}

i32 uart_try_get_char(void)
{
    if ((uart_read_register(UART_LSR) & UART_LSR_DATA_READY) == 0) {
        return -1;
    }

    return (i32)uart_read_register(UART_RHR);
}

void uart_enable_receive_interrupt(void)
{
    u8 value = uart_read_register(UART_IER);
    uart_write_register(UART_IER, value | UART_IER_RX_ENABLE);
}

void uart_handle_interrupt(void)
{
    for (;;) {
        i32 character = uart_try_get_char();

        if (character < 0) {
            break;
        }

        console_receive_char(character);
    }
}