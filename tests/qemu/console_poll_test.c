/*
 * console_poll_test.c — QEMU UART/Console 轮询冒烟测试
 *
 * 不依赖 Trap、PLIC、用户进程、文件系统和 Shell。
 * 完全通过轮询 uart_try_get_char() 接收输入，
 * 通过 console_receive_char() → 环形缓冲区 → console_try_read_kernel()
 * 处理字符并验证结果。
 *
 * 编译条件：定义 MINIRV_CONSOLE_POLL_TEST
 *
 * 测试序列：
 *   QEMU 脚本发送: a b c Backspace d Enter
 *   预期读取: "abd\n"
 */

#include "../../kernel/include/base/types.h"
#include "../../kernel/include/api/io/console.h"
#include "../../kernel/io/console/console_internal.h"
#include "../../kernel/io/uart/uart_internal.h"
#include "console_poll_test.h"

#ifdef MINIRV_CONSOLE_POLL_TEST

/* 简单字符串输出辅助，仅用于测试标记 */
static void uart_puts(const char *s)
{
    for (; *s; s++) {
        uart_put_char(*s);
    }
}

void console_poll_test_run(void)
{
    u8 line[MINIRV_CONSOLE_INPUT_SIZE];
    isize n;
    int test_done = 0;

    /* 1. 初始化早期 UART */
    uart_init_early();

    /* 2. 初始化 Console */
    console_system_init();

    /* 3. 输出就绪标记 */
    uart_puts("[io-test] ready\n");

    /* 4-6. 轮询循环 */
    while (!test_done) {
        i32 ch = uart_try_get_char();
        if (ch >= 0) {
            console_receive_char(ch);
        }

        n = console_try_read_kernel(line, sizeof(line));
        if (n > 0) {
            /* 7. 读到完整行，输出内容 */
            uart_puts("[io-test] line=");
            for (isize i = 0; i < n; i++) {
                uart_put_char((i32)line[i]);
            }

            /* 8-9. 比对预期内容 */
            if (n == 4 &&
                line[0] == 'a' &&
                line[1] == 'b' &&
                line[2] == 'd' &&
                line[3] == '\n') {
                uart_puts("[io-test] pass\n");
            } else {
                uart_puts("[io-test] fail\n");
            }

            test_done = 1;
        }

        /*
         * 简单忙等待，避免过度占用 UART 读取。
         * 在真实硬件/QEMU 上 UART 速度足够慢，此循环已足够。
         */
        for (volatile int delay = 0; delay < 1000; delay++) {
            /* 空循环 */
        }
    }

    /* 10. 测试结束，自旋等待脚本终止 QEMU */
    for (;;) {
        /* 自旋 */
    }
}

#endif /* MINIRV_CONSOLE_POLL_TEST */
