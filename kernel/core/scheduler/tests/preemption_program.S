    .section .rodata.preemption_program, "a", @progbits
    .balign 4096
    .globl preemption_program_start
    .globl preemption_program_end
    .type preemption_program_start, @function
    .option push
    .option norelax

    .macro check_register register, expected
    li t0, \expected
    bne \register, t0, .Lpreemption_failure
    .endm

preemption_program_start:
    mv s2, a0
    li s0, 0x210
    li s1, 0x211
    li s7, 0x217
    li s8, 0x218
    li s9, 0x219
    li s10, 0x21a
    li s11, 0x21b
    li gp, 0x430
    li tp, 0x540
    li ra, 0x650
    li t3, 0x760
    li t4, 0x870
    li t5, 0x980
    li t6, 0xa90

    li t0, 4
    bltu s2, t0, .Lpreemption_hog
    beq s2, t0, .Lpreemption_controller
    li t0, 5
    beq s2, t0, .Lpreemption_attached
    j .Lpreemption_failure

.Lpreemption_hog:
    li s3, 0x4000
    slli t0, s2, 3
    add s4, s3, t0
    addi s5, s3, 32

.Lpreemption_hog_loop:
    ld t0, 0(s4)
    addi t0, t0, 1
    sd t0, 0(s4)
    ld t1, 0(s5)
    beqz t1, .Lpreemption_hog_loop
    j .Lpreemption_validate

.Lpreemption_controller:
.Lpreemption_controller_retry:
    li a0, 0x45
    li a7, 123
    ecall
    beqz a0, .Lpreemption_controller_retry
    li t0, 0x5a
    bne a0, t0, .Lpreemption_failure
    j .Lpreemption_validate

.Lpreemption_attached:
    li a7, 125
    ecall
    j .Lpreemption_failure

.Lpreemption_validate:
    check_register s0, 0x210
    check_register s1, 0x211
    check_register s7, 0x217
    check_register s8, 0x218
    check_register s9, 0x219
    check_register s10, 0x21a
    check_register s11, 0x21b
    check_register gp, 0x430
    check_register tp, 0x540
    check_register ra, 0x650
    check_register t3, 0x760
    check_register t4, 0x870
    check_register t5, 0x980
    check_register t6, 0xa90

    addi a0, s2, 0x70
    li a7, 124
    ecall
    j .Lpreemption_failure

.Lpreemption_failure:
    addi a0, s2, 0x100
    li a7, 124
    ecall
.Lpreemption_hang:
    j .Lpreemption_hang

preemption_program_end:
    .option pop
    .size preemption_program_start, \
        preemption_program_end - preemption_program_start
