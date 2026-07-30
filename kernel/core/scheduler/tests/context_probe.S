    .section .text.scheduler.test, "ax"
    .globl scheduler_test_context_probe
    .type scheduler_test_context_probe, @function
    .align 2
scheduler_test_context_probe:
    addi sp, sp, -112
    sd ra, 0(sp)
    sd s0, 8(sp)
    sd s1, 16(sp)
    sd s2, 24(sp)
    sd s3, 32(sp)
    sd s4, 40(sp)
    sd s5, 48(sp)
    sd s6, 56(sp)
    sd s7, 64(sp)
    sd s8, 72(sp)
    sd s9, 80(sp)
    sd s10, 88(sp)
    sd s11, 96(sp)

    li s0, 0x101
    li s1, 0x202
    li s2, 0x303
    li s3, 0x404
    li s4, 0x505
    li s5, 0x606
    li s6, 0x707
    li s7, 0x808
    li s8, 0x909
    li s9, 0xa0a
    li s10, 0xb0b
    li s11, 0xc0c

    call scheduler_yield

    li t0, 0x101
    bne s0, t0, .Lcontext_probe_failed
    li t0, 0x202
    bne s1, t0, .Lcontext_probe_failed
    li t0, 0x303
    bne s2, t0, .Lcontext_probe_failed
    li t0, 0x404
    bne s3, t0, .Lcontext_probe_failed
    li t0, 0x505
    bne s4, t0, .Lcontext_probe_failed
    li t0, 0x606
    bne s5, t0, .Lcontext_probe_failed
    li t0, 0x707
    bne s6, t0, .Lcontext_probe_failed
    li t0, 0x808
    bne s7, t0, .Lcontext_probe_failed
    li t0, 0x909
    bne s8, t0, .Lcontext_probe_failed
    li t0, 0xa0a
    bne s9, t0, .Lcontext_probe_failed
    li t0, 0xb0b
    bne s10, t0, .Lcontext_probe_failed
    li t0, 0xc0c
    bne s11, t0, .Lcontext_probe_failed

    li a0, 0
    j .Lcontext_probe_restore

.Lcontext_probe_failed:
    li a0, 1

.Lcontext_probe_restore:
    ld s11, 96(sp)
    ld s10, 88(sp)
    ld s9, 80(sp)
    ld s8, 72(sp)
    ld s7, 64(sp)
    ld s6, 56(sp)
    ld s5, 48(sp)
    ld s4, 40(sp)
    ld s3, 32(sp)
    ld s2, 24(sp)
    ld s1, 16(sp)
    ld s0, 8(sp)
    ld ra, 0(sp)
    addi sp, sp, 112
    ret

    .size scheduler_test_context_probe, . - scheduler_test_context_probe
