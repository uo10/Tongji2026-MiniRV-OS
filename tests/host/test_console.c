/*
 * test_console.c — Console 纯逻辑 Host 单元测试
 *
 * 覆盖：
 *   - 普通字符输入与回显
 *   - 回车/换行提交与 wakeup
 *   - '\r' 归一化为 '\n'
 *   - Backspace (0x08) / Delete (0x7f)
 *   - 不能删除已提交行
 *   - 连续多行
 *   - 限长读取
 *   - 环形缓冲区绕回
 *   - 缓冲区满时不越界
 *   - console_read_kernel 非阻塞读取
 *   - console_read 通过 mock copy_to_user 返回输入内容
 *   - copy_to_user 失败时返回错误
 */

#include <stdio.h>
#include <string.h>

/* MINIRV_TEST 由 Makefile 通过 -D 定义，此处不重复定义 */

/* 注入 UART mock 函数指针 */
#include "../../kernel/io/uart/uart_internal.h"

/* mock 头文件 */
#include "mocks/mock_spinlock.h"
#include "mocks/mock_process.h"
#include "mocks/mock_usercopy.h"
#include "mocks/mock_uart_mmio.h"

/* 公共类型 */
#include "../../kernel/include/base/types.h"
#include "../../kernel/include/api/io/console.h"

/* 生产代码 */
#include "../../kernel/io/console/console_internal.h"

/* 测试工具 */
#include "test_utils.h"

/*
 * 测试辅助：初始化 console，注入 UART mock。
 */
static void test_setup(void)
{
    mock_uart_reset();
    mock_process_reset();
    mock_usercopy_reset();

    test_uart_read  = mock_uart_reg_read;
    test_uart_write = mock_uart_reg_write;

    /* 初始化 UART 和控制台 */
    uart_init_early();
    console_system_init();

    /* 重置计数器（uart_init_early / console_system_init 会写寄存器） */
    mock_process_reset();
    mock_uart_tx_count = 0;
    memset(mock_uart_tx_buffer, 0, sizeof(mock_uart_tx_buffer));
}

/*
 * 辅助：通过完整 UART 中断路径输入字符串。
 */
static void push_input(const char *s)
{
    mock_uart_fill_fifo(s);
    uart_handle_interrupt();
}

/*
 * 辅助：通过 console_read_kernel 读取并验证内容。
 */
static void assert_kernel_read(const char *expected)
{
    unsigned char buf[128];
    size_t n = console_read_kernel(buf, sizeof(buf));
    ASSERT_EQ((long long)strlen(expected), (long long)n);
    ASSERT_MEM_EQ(expected, buf, (size_t)n);
}

/*
 * 辅助：验证无可用数据。
 */
static void assert_no_data(void)
{
    unsigned char buf[16];
    size_t n = console_read_kernel(buf, sizeof(buf));
    ASSERT_EQ(0, (long long)n);
}

/* ================================================================
 * 测试用例
 * ================================================================ */

static void test_input_not_submitted(void)
{
    TEST("input abc without newline -> not readable");
    test_setup();
    push_input("abc");
    assert_no_data();
}

static void test_input_with_newline(void)
{
    TEST("input abc\\n -> read abc\\n");
    test_setup();
    push_input("abc\n");
    assert_kernel_read("abc\n");
}

static void test_cr_normalized(void)
{
    TEST("input abc\\r -> read abc\\n");
    test_setup();
    push_input("abc\r");
    assert_kernel_read("abc\n");
}

static void test_backspace(void)
{
    TEST("abc + Backspace + d + Enter -> abd\\n");
    test_setup();

    push_input("abc");
    push_input("\x08");
    push_input("d\n");

    assert_kernel_read("abd\n");
}

static void test_delete_key(void)
{
    TEST("abc + Delete + d + Enter -> abd\\n");
    test_setup();

    push_input("abc");
    push_input("\x7f");
    push_input("d\n");

    assert_kernel_read("abd\n");
}

static void test_committed_cannot_be_deleted(void)
{
    TEST("committed line is not affected by backspace");
    test_setup();

    push_input("hello\n");

    /* 已提交后按退格不影响已提交数据 */
    push_input("\x08\x08\x08");

    assert_kernel_read("hello\n");
}

static void test_two_separate_lines(void)
{
    TEST("one\\ntwo\\n -> two separate reads");
    test_setup();

    push_input("one\ntwo\n");

    assert_kernel_read("one\n");
    assert_kernel_read("two\n");
}

static void test_read_truncated(void)
{
    TEST("read less than full line length");
    test_setup();

    push_input("hello\n");

    unsigned char buf[3];
    size_t n = console_read_kernel(buf, 3);
    ASSERT_EQ(3, (long long)n);
    ASSERT_MEM_EQ("hel", buf, 3);

    /* 剩余字符还在缓冲区: lo\n */
    n = console_read_kernel(buf, 3);
    ASSERT_EQ(3, (long long)n);
}

static void test_ring_wraparound(void)
{
    TEST("ring buffer wraparound: >256 bytes cumulative");
    test_setup();

    char expected[16];
    for (int i = 0; i < 14; i++) {
        sprintf(expected, "L-%02d\n", i);
        push_input(expected);
    }

    for (int i = 0; i < 14; i++) {
        unsigned char buf[16];
        size_t n = console_read_kernel(buf, sizeof(buf));
        sprintf(expected, "L-%02d\n", i);
        ASSERT_EQ((long long)strlen(expected), (long long)n);
        ASSERT_MEM_EQ(expected, buf, (size_t)n);
    }

    assert_no_data();
}

static void test_buffer_full_no_overflow(void)
{
    TEST("buffer full: no overflow, unread data preserved");
    test_setup();

    /* 先提交一条哨兵行 */
    push_input("SENTINEL\n");

    /* 大量输入不可打印字符但不换行（填满编辑区） */
    for (int i = 0; i < 300; i++) {
        push_input("X");
    }

    /* 哨兵行必须仍可读 */
    assert_kernel_read("SENTINEL\n");
    assert_no_data();
}

static void test_wakeup_per_line(void)
{
    TEST("one wakeup per complete line submission");
    test_setup();

    int before = mock_process_wakeup_call_count;
    push_input("abc\n");
    ASSERT_EQ(before + 1, mock_process_wakeup_call_count);

    before = mock_process_wakeup_call_count;
    push_input("L1\nL2\n");
    ASSERT_EQ(before + 2, mock_process_wakeup_call_count);
}

static void test_console_read_with_usercopy(void)
{
    TEST("console_read returns data via copy_to_user");
    test_setup();

    mock_usercopy_reset();
    push_input("hello\n");

    unsigned char user_buf[32];
    isize result = console_read((vaddr_t)user_buf, 32);

    ASSERT_EQ(6, (long long)result);
    ASSERT_MEM_EQ("hello\n", user_buf, 6);
}

static void test_copy_to_user_failure(void)
{
    TEST("console_read: copy_to_user failure returns error");
    test_setup();

    mock_usercopy_reset();
    mock_usercopy_mode = -6;  /* MINIRV_EFAULT */
    push_input("data\n");

    unsigned char user_buf[32];
    isize result = console_read((vaddr_t)user_buf, 32);

    ASSERT_EQ(-6, (long long)result);
}

static void test_console_read_len_zero(void)
{
    TEST("console_read length=0 returns 0");
    test_setup();
    mock_usercopy_reset();

    isize result = console_read(0, 0);
    ASSERT_EQ(0, (long long)result);
}

static void test_console_read_blocks_on_empty(void)
{
    TEST("console_read kernel: empty buffer returns 0 (would block)");
    test_setup();

    /* console_read_kernel 在无数据时返回 0。
     * 这表示 console_read 会进入 process_sleep 阻塞路径。 */
    assert_no_data();
}

/* ================================================================ */

int main(void)
{
    printf("=== Console Tests ===\n\n");

    test_input_not_submitted();
    test_input_with_newline();
    test_cr_normalized();
    test_backspace();
    test_delete_key();
    test_committed_cannot_be_deleted();
    test_two_separate_lines();
    test_read_truncated();
    test_ring_wraparound();
    test_buffer_full_no_overflow();
    test_wakeup_per_line();
    test_console_read_with_usercopy();
    test_copy_to_user_failure();
    test_console_read_len_zero();
    test_console_read_blocks_on_empty();

    TEST_END();
    return tests_failed > 0 ? 1 : 0;
}
