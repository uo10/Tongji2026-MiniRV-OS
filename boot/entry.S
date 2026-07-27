#include "include/boot_config.h"

    .section .text.boot, "ax"
    .globl _start
    .type _start, @function
    .align 2
_start:
    csrr a0, mhartid
    li t0, MINIRV_BOOT_MAX_HARTS
    bgeu a0, t0, .Lpark_machine

    la t0, __boot_stack_bottom
    li t1, MINIRV_BOOT_STACK_SIZE
    addi t2, a0, 1
    mul t1, t1, t2
    add sp, t0, t1
    mv tp, a0

    bnez a0, .Lwait_for_bss

    la t0, __bss_start
    la t1, __bss_end
.Lclear_bss:
    bgeu t0, t1, .Lpublish_bss_ready
    sd zero, 0(t0)
    addi t0, t0, 8
    j .Lclear_bss

.Lpublish_bss_ready:
    fence rw, rw
    la t0, boot_bss_ready
    li t1, 1
    sw t1, 0(t0)
    j .Lconfigure_machine

.Lwait_for_bss:
    la t0, boot_bss_ready
.Lwait_for_bss_loop:
    lw t1, 0(t0)
    beqz t1, .Lwait_for_bss_loop
    fence r, rw

.Lconfigure_machine:
    csrw mie, zero
    csrw satp, zero
    sfence.vma zero, zero

    li t0, -1
    csrw medeleg, t0
    csrw mideleg, t0

    li t0, -1
    csrw pmpaddr0, t0
    li t0, 0x0f
    csrw pmpcfg0, t0

    li t0, 7
    csrw mcounteren, t0
    csrw mscratch, zero

    li t0, (3 << 11)
    csrc mstatus, t0
    li t0, (1 << 11)
    csrs mstatus, t0
    li t0, (1 << 3)
    csrc mstatus, t0

    la t0, .Lsupervisor_entry
    csrw mepc, t0
    fence.i
    mret

.Lsupervisor_entry:
    csrci sstatus, 2
    csrw sie, zero
    la t0, .Learly_supervisor_trap
    csrw stvec, t0

    call kernel_main

.Lpark_supervisor:
    wfi
    j .Lpark_supervisor

.Learly_supervisor_trap:
    csrci sstatus, 2
    j .Lpark_supervisor

.Lpark_machine:
    wfi
    j .Lpark_machine

    .size _start, . - _start

    .section .data.boot, "aw"
    .globl boot_bss_ready
    .align 2
boot_bss_ready:
    .word 0

    .section .bss.boot_stacks, "aw", @nobits
    .globl __boot_stack_bottom
    .globl __boot_stack_top
    .align 12
__boot_stack_bottom:
    .space MINIRV_BOOT_STACK_SIZE * MINIRV_BOOT_MAX_HARTS
__boot_stack_top:
