.section .text.init
.globl _start
_start:
    csrr a0, mhartid
    bnez a0, halt

    la sp, _stack_top

    la a0, _bss_start
    la a1, _bss_end
    bgeu a0, a1, bss_done
bss_clear:
    sd zero, (a0)
    addi a0, a0, 8
    bltu a0, a1, bss_clear
bss_done:
    call kernel_test_main

halt:
    wfi
    j halt

.section .bss
.align 12
_stack_bottom:
    .skip 4096
_stack_top:
