/*
 * test_uart.c — UART 寄存器访问 Host 单元测试
 *
 * 覆盖：
 *   - LSR 无 DATA_READY 时 uart_try_get_char 返回 -1
 *   - LSR 有 DATA_READY 时正确读取 RHR
 *   - uart_handle_interrupt 读空 FIFO 并交给 console_receive_char
 */

#include <stdio.h>
#include <string.h>

/* MINIRV_TEST 由 Makefile 通过 -D 定义 */

#include "../../kernel/io/uart/uart_internal.h"
#include "mocks/mock_spinlock.h"
#include "mocks/mock_process.h"
#include "mocks/mock_usercopy.h"
#include "mocks/mock_uart_mmio.h"
#include "../../kernel/include/base/types.h"
#include "../../kernel/include/api/io/console.h"
#include "../../kernel/io/console/console_internal.h"
#include "test_utils.h"

static void test_setup(void)
{
    mock_uart_reset();
    mock_process_reset();
    mock_usercopy_reset();

    test_uart_read  = mock_uart_reg_read;
    test_uart_write = mock_uart_reg_write;

    uart_init_early();
    console_system_init();

    mock_process_reset();
    mock_uart_tx_count = 0;
    memset(mock_uart_tx_buffer, 0, sizeof(mock_uart_tx_buffer));
}

static void test_no_data_ready_returns_minus_one(void)
{
    TEST("uart_try_get_char: no DATA_READY -> -1");
    test_setup();

    /* mock 初始无数据 */
    i32 ch = uart_try_get_char();
    ASSERT_EQ(-1, (long long)ch);
}

static void test_data_ready_reads_char(void)
{
    TEST("uart_try_get_char: DATA_READY + RHR='A' -> 'A'");
    test_setup();

    mock_uart_fill_fifo("A");

    i32 ch = uart_try_get_char();
    ASSERT_EQ('A', (long long)ch);

    /* 读完后再读应返回 -1 */
    ch = uart_try_get_char();
    ASSERT_EQ(-1, (long long)ch);
}

static void test_handle_interrupt_drains_fifo(void)
{
    TEST("uart_handle_interrupt: FIFO 'abc\\n' -> console reads 'abc\\n'");
    test_setup();

    /*
     * 模拟 FIFO 中有 "abc\n"，
     * uart_handle_interrupt 应读出所有字符交给 console_receive_char，
     * 换行符触发提交，数据可被 console_read_kernel 读取。
     */
    mock_uart_fill_fifo("abc\n");
    uart_handle_interrupt();

    unsigned char buf[16];
    size_t n = console_read_kernel(buf, sizeof(buf));
    ASSERT_EQ(4, (long long)n);
    ASSERT_MEM_EQ("abc\n", buf, 4);
}

static void test_handle_interrupt_empty_fifo(void)
{
    TEST("uart_handle_interrupt: empty FIFO is no-op");
    test_setup();

    /* 空 FIFO 调用中断处理不应崩溃 */
    uart_handle_interrupt();

    /* 控制台应无数据 */
    unsigned char buf[4];
    size_t n = console_read_kernel(buf, sizeof(buf));
    ASSERT_EQ(0, (long long)n);
}

int main(void)
{
    printf("=== UART Tests ===\n\n");

    test_no_data_ready_returns_minus_one();
    test_data_ready_reads_char();
    test_handle_interrupt_drains_fifo();
    test_handle_interrupt_empty_fifo();

    TEST_END();
    return tests_failed > 0 ? 1 : 0;
}
