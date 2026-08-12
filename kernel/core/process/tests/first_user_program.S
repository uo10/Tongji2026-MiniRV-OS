    .section .rodata.first_user_program, "a", @progbits
    .balign 4096
    .globl exec_test_target_program_start
    .globl exec_test_target_program_end
    .type exec_test_target_program_start, @function
    .option push
    .option norelax

    .equ FIRST_USER_DATA, 0x12000
    .equ FIRST_USER_STACK_BASE, 0x3fffffd000
    .equ FIRST_USER_STACK_TOP, 0x3fffffe000
    .equ SYS_EXIT, 2
    .equ SYS_REPORT, 117

    .macro check_zero register
    bnez \register, .Lfirst_user_failure
    .endm

    .macro check_byte address, offset, value
    lbu t4, \offset(\address)
    li t5, \value
    bne t4, t5, .Lfirst_user_failure
    .endm

exec_test_target_program_start:
    check_zero ra
    check_zero gp
    check_zero tp
    check_zero t0
    check_zero t1
    check_zero t2
    check_zero s0
    check_zero s1
    check_zero s2
    check_zero s3
    check_zero s4
    check_zero s5
    check_zero s6
    check_zero s7
    check_zero s8
    check_zero s9
    check_zero s10
    check_zero s11
    check_zero t3
    check_zero t4
    check_zero t5
    check_zero t6
    check_zero a2
    check_zero a3
    check_zero a4
    check_zero a5
    check_zero a6
    check_zero a7

    mv s0, a0
    mv s1, a1
    mv s2, sp
    li t0, 1
    bne s0, t0, .Lfirst_user_failure
    bne s1, s2, .Lfirst_user_failure
    andi t0, s2, 15
    bnez t0, .Lfirst_user_failure
    li t0, FIRST_USER_STACK_BASE
    bltu s1, t0, .Lfirst_user_failure
    li t0, FIRST_USER_STACK_TOP
    bgeu s1, t0, .Lfirst_user_failure

    ld t3, 0(s1)
    beqz t3, .Lfirst_user_failure
    check_byte t3, 0, 'i'
    check_byte t3, 1, 'n'
    check_byte t3, 2, 'i'
    check_byte t3, 3, 't'
    check_byte t3, 4, 0
    ld t3, 8(s1)
    bnez t3, .Lfirst_user_failure

    li t0, FIRST_USER_DATA
    ld t1, 0(t0)
    li t2, 0x1122334455667788
    bne t1, t2, .Lfirst_user_failure
    ld t1, 8(t0)
    li t2, 0x8877665544332211
    bne t1, t2, .Lfirst_user_failure
    ld t1, 16(t0)
    bnez t1, .Lfirst_user_failure
    li t1, 0x5aa55aa55aa55aa5
    sd t1, 32(t0)

    li a0, 1
    mv a1, s0
    mv a2, s1
    mv a3, s2
    li a7, SYS_REPORT
    ecall
    bnez a0, .Lfirst_user_failure
    li a0, 0x41
    li a7, SYS_EXIT
    ecall

.Lfirst_user_failure:
    li a0, 2
    li a1, 0
    li a2, 0
    li a3, 0
    li a7, SYS_REPORT
    ecall
    li a0, 0x7f
    li a7, SYS_EXIT
    ecall
.Lfirst_user_hang:
    j .Lfirst_user_hang

exec_test_target_program_end:
    .option pop
    .size exec_test_target_program_start, \
        exec_test_target_program_end - exec_test_target_program_start
