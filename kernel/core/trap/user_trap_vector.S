#include "trap_frame.h"

    .section .text.trampoline, "ax"
    .globl user_trap_vector
    .type user_trap_vector, @function
    .align 2
user_trap_vector:
    csrrw a0, sscratch, a0

    sd ra, MINIRV_TRAP_FRAME_RA(a0)
    sd sp, MINIRV_TRAP_FRAME_SP(a0)
    sd gp, MINIRV_TRAP_FRAME_GP(a0)
    sd tp, MINIRV_TRAP_FRAME_TP(a0)
    sd t0, MINIRV_TRAP_FRAME_T0(a0)
    sd t1, MINIRV_TRAP_FRAME_T1(a0)
    sd t2, MINIRV_TRAP_FRAME_T2(a0)
    sd s0, MINIRV_TRAP_FRAME_S0(a0)
    sd s1, MINIRV_TRAP_FRAME_S1(a0)
    sd a1, MINIRV_TRAP_FRAME_A1(a0)
    sd a2, MINIRV_TRAP_FRAME_A2(a0)
    sd a3, MINIRV_TRAP_FRAME_A3(a0)
    sd a4, MINIRV_TRAP_FRAME_A4(a0)
    sd a5, MINIRV_TRAP_FRAME_A5(a0)
    sd a6, MINIRV_TRAP_FRAME_A6(a0)
    sd a7, MINIRV_TRAP_FRAME_A7(a0)
    sd s2, MINIRV_TRAP_FRAME_S2(a0)
    sd s3, MINIRV_TRAP_FRAME_S3(a0)
    sd s4, MINIRV_TRAP_FRAME_S4(a0)
    sd s5, MINIRV_TRAP_FRAME_S5(a0)
    sd s6, MINIRV_TRAP_FRAME_S6(a0)
    sd s7, MINIRV_TRAP_FRAME_S7(a0)
    sd s8, MINIRV_TRAP_FRAME_S8(a0)
    sd s9, MINIRV_TRAP_FRAME_S9(a0)
    sd s10, MINIRV_TRAP_FRAME_S10(a0)
    sd s11, MINIRV_TRAP_FRAME_S11(a0)
    sd t3, MINIRV_TRAP_FRAME_T3(a0)
    sd t4, MINIRV_TRAP_FRAME_T4(a0)
    sd t5, MINIRV_TRAP_FRAME_T5(a0)
    sd t6, MINIRV_TRAP_FRAME_T6(a0)

    csrr t0, sscratch
    sd t0, MINIRV_TRAP_FRAME_A0(a0)

    ld sp, MINIRV_TRAP_FRAME_KERNEL_SP(a0)
    ld tp, MINIRV_TRAP_FRAME_KERNEL_HART_ID(a0)
    ld gp, MINIRV_TRAP_FRAME_KERNEL_GP(a0)
    ld t0, MINIRV_TRAP_FRAME_KERNEL_SATP(a0)
    ld t1, MINIRV_TRAP_FRAME_KERNEL_TRAP(a0)
    csrw satp, t0
    sfence.vma zero, zero
    jr t1

    .size user_trap_vector, . - user_trap_vector

    .globl user_trap_return_asm
    .type user_trap_return_asm, @function
    .align 2
user_trap_return_asm:
    csrw satp, a1
    sfence.vma zero, zero
    csrw sscratch, a0

    ld ra, MINIRV_TRAP_FRAME_RA(a0)
    ld sp, MINIRV_TRAP_FRAME_SP(a0)
    ld gp, MINIRV_TRAP_FRAME_GP(a0)
    ld tp, MINIRV_TRAP_FRAME_TP(a0)
    ld t0, MINIRV_TRAP_FRAME_T0(a0)
    ld t1, MINIRV_TRAP_FRAME_T1(a0)
    ld t2, MINIRV_TRAP_FRAME_T2(a0)
    ld s0, MINIRV_TRAP_FRAME_S0(a0)
    ld s1, MINIRV_TRAP_FRAME_S1(a0)
    ld a1, MINIRV_TRAP_FRAME_A1(a0)
    ld a2, MINIRV_TRAP_FRAME_A2(a0)
    ld a3, MINIRV_TRAP_FRAME_A3(a0)
    ld a4, MINIRV_TRAP_FRAME_A4(a0)
    ld a5, MINIRV_TRAP_FRAME_A5(a0)
    ld a6, MINIRV_TRAP_FRAME_A6(a0)
    ld a7, MINIRV_TRAP_FRAME_A7(a0)
    ld s2, MINIRV_TRAP_FRAME_S2(a0)
    ld s3, MINIRV_TRAP_FRAME_S3(a0)
    ld s4, MINIRV_TRAP_FRAME_S4(a0)
    ld s5, MINIRV_TRAP_FRAME_S5(a0)
    ld s6, MINIRV_TRAP_FRAME_S6(a0)
    ld s7, MINIRV_TRAP_FRAME_S7(a0)
    ld s8, MINIRV_TRAP_FRAME_S8(a0)
    ld s9, MINIRV_TRAP_FRAME_S9(a0)
    ld s10, MINIRV_TRAP_FRAME_S10(a0)
    ld s11, MINIRV_TRAP_FRAME_S11(a0)
    ld t3, MINIRV_TRAP_FRAME_T3(a0)
    ld t4, MINIRV_TRAP_FRAME_T4(a0)
    ld t5, MINIRV_TRAP_FRAME_T5(a0)
    ld t6, MINIRV_TRAP_FRAME_T6(a0)
    ld a0, MINIRV_TRAP_FRAME_A0(a0)
    sret

    .size user_trap_return_asm, . - user_trap_return_asm
