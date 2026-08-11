#ifndef MINIRV_CONSOLE_POLL_TEST_H
#define MINIRV_CONSOLE_POLL_TEST_H

/*
 * QEMU UART/Console 轮询冒烟测试入口。
 *
 * 仅在 MINIRV_CONSOLE_POLL_TEST 宏定义时参与编译。
 *
 * 由专用测试构建入口调用（如 kernel/test/ 或测试 main），
 * 不得在正常 main() 中无条件调用。
 *
 * 测试流程：
 *   1. 初始化 UART 和 Console
 *   2. 输出 [io-test] ready
 *   3. 轮询 uart_try_get_char() → console_receive_char()
 *   4. 通过 console_try_read_kernel() 检查完整行
 *   5. 比对内容，输出 pass 或 fail
 *   6. 自旋等待 QEMU 终止
 */
#ifdef MINIRV_CONSOLE_POLL_TEST
void console_poll_test_run(void);
#endif

#endif
