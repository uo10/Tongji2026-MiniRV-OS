    .section .text.trap_register_probe, "ax"
    .globl trap_register_probe
    .type trap_register_probe, @function
    .align 2
trap_register_probe:
    addi sp, sp, -16
    sd ra, 0(sp)
    sd s0, 8(sp)
    mv s0, a0

    li t0, 0x101
    li t1, 0x102
    li t2, 0x103
    li t3, 0x104
    li t4, 0x105
    li t5, 0x106
    li t6, 0x107
    li a0, 0x201
    li a1, 0x202
    li a2, 0x203
    li a3, 0x204
    li a4, 0x205
    li a5, 0x206
    li a6, 0x207
    li a7, 0x208

    csrsi sstatus, 2
    wfi
    wfi
    wfi
    wfi
    csrci sstatus, 2

    sd t0, 0(s0)
    sd t1, 8(s0)
    sd t2, 16(s0)
    sd t3, 24(s0)
    sd t4, 32(s0)
    sd t5, 40(s0)
    sd t6, 48(s0)
    sd a0, 56(s0)
    sd a1, 64(s0)
    sd a2, 72(s0)
    sd a3, 80(s0)
    sd a4, 88(s0)
    sd a5, 96(s0)
    sd a6, 104(s0)
    sd a7, 112(s0)

    ld s0, 8(sp)
    ld ra, 0(sp)
    addi sp, sp, 16
    ret

    .size trap_register_probe, . - trap_register_probe
