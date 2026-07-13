/*
 * test_usercopy.c — 用户复制接口 Host 单元测试
 *
 * 覆盖：
 *   - copy_to_user 成功
 *   - copy_to_user 失败
 *   - copy_from_user 成功
 *   - copy_from_user 失败
 *   - console_write 通过 mock copy_from_user 输出字符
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
#include "../../kernel/include/base/error.h"
#include "../../kernel/include/api/io/console.h"
#include "../../kernel/include/api/core/usercopy.h"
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

static void test_copy_to_user_success(void)
{
    TEST("copy_to_user: successful copy");
    test_setup();

    mock_usercopy_reset();
    const char *src = "test_data";
    unsigned char dst[16];
    memset(dst, 0, sizeof(dst));

    i32 result = copy_to_user(0, (vaddr_t)dst, src, 9);

    ASSERT_EQ(0, (long long)result);
    ASSERT_MEM_EQ("test_data", dst, 9);

    /* 验证 mock 缓冲区也记录了 */
    ASSERT_MEM_EQ("test_data", mock_usercopy_buffer, 9);
}

static void test_copy_to_user_failure(void)
{
    TEST("copy_to_user: failure returns error code");
    test_setup();

    mock_usercopy_reset();
    mock_usercopy_mode = -6;  /* MINIRV_EFAULT */

    unsigned char dst[16];
    i32 result = copy_to_user(0, (vaddr_t)dst, "data", 4);

    ASSERT_EQ(-6, (long long)result);
}

static void test_copy_from_user_success(void)
{
    TEST("copy_from_user: successful copy");
    test_setup();

    mock_usercopy_reset();
    const char *user_data = "user_input";
    unsigned char kbuf[16];
    memset(kbuf, 0, sizeof(kbuf));

    i32 result = copy_from_user(0, kbuf, (vaddr_t)user_data, 10);

    ASSERT_EQ(0, (long long)result);
    ASSERT_MEM_EQ("user_input", kbuf, 10);
}

static void test_copy_from_user_failure(void)
{
    TEST("copy_from_user: failure returns error code");
    test_setup();

    mock_usercopy_reset();
    mock_usercopy_mode = -6;

    unsigned char kbuf[16];
    i32 result = copy_from_user(0, kbuf, (vaddr_t)"data", 4);

    ASSERT_EQ(-6, (long long)result);
}

/*
 * console_write 集成测试：
 * 通过 mock copy_from_user 将用户数据写入 UART 输出。
 */
static void test_console_write_output(void)
{
    TEST("console_write: writes user data to UART via copy_from_user");
    test_setup();

    mock_usercopy_reset();
    const char *msg = "Hello World\n";

    isize count = console_write((vaddr_t)msg, strlen(msg));
    ASSERT_EQ((long long)strlen(msg), (long long)count);

    /*
     * console_write 调用 copy_from_user 获取数据，
     * 然后逐字符调用 uart_put_char。
     *
     * uart_put_char 将字符发送到 mock_uart_tx_buffer。
     * 注意 uart_put_char 会将 \n 转换为 \r\n。
     */
    ASSERT_MEM_EQ("Hello World\r\n", mock_uart_tx_buffer, 13);
}

static void test_console_write_partial(void)
{
    TEST("console_write: partial write (data larger than 64-byte chunk)");
    test_setup();

    mock_usercopy_reset();

    /* 构造 100 字节的数据 */
    char data[100];
    memset(data, 'X', 100);
    data[99] = '\n';

    isize count = console_write((vaddr_t)data, 100);

    /* 应写入全部 100 字节（\n → \r\n 所以实际 TX 为 101） */
    ASSERT_EQ(100, (long long)count);
    ASSERT_EQ(101, (long long)mock_uart_tx_count);
}

static void test_console_write_copy_from_user_fails(void)
{
    TEST("console_write: copy_from_user failure returns error");
    test_setup();

    mock_usercopy_reset();
    mock_usercopy_mode = -6;

    isize count = console_write((vaddr_t)"msg", 3);
    ASSERT_EQ(-6, (long long)count);
}

int main(void)
{
    printf("=== Usercopy Tests ===\n\n");

    test_copy_to_user_success();
    test_copy_to_user_failure();
    test_copy_from_user_success();
    test_copy_from_user_failure();
    test_console_write_output();
    test_console_write_partial();
    test_console_write_copy_from_user_fails();

    TEST_END();
    return tests_failed > 0 ? 1 : 0;
}
