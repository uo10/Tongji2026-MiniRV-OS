#
# start.S — QEMU 测试专用最小 RISC-V 启动代码
#
# 仅用于 MINIRV_CONSOLE_POLL_TEST 测试内核。
# 不替代 boot/ 下的正式启动代码。
#
# 职责：
#   1. 设置启动栈
#   2. 清零 BSS
#   3. 跳转到 console_poll_test_run()
#   4. 永不返回
#
# QEMU virt 机器：
#   - 内核加载到 0x80000000
#   - 所有 hart 从 _start 进入
#   - 测试只用 hart 0
#

.section .text.init
.globl _start
_start:
    # 检查 hart ID（仅 hart 0 运行测试）
    csrr a0, mhartid
    bnez a0, halt

    # 设置启动栈（放在 BSS 之后 4KB 对齐处）
    la sp, _stack_top

    # 清零 BSS
    la a0, _bss_start
    la a1, _bss_end
    bge a0, a1, bss_done
bss_clear:
    sd zero, (a0)
    addi a0, a0, 8
    blt a0, a1, bss_clear
bss_done:

    # 跳转到测试入口
    call console_poll_test_run

halt:
    # 自旋等待
    wfi
    j halt


# 启动栈放在 BSS 之后
.section .bss
.align 12  # 4KB 对齐
_stack_bottom:
    .skip 4096
_stack_top:

