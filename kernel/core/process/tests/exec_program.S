    .section .rodata.exec_boot_program, "a", @progbits
    .balign 4096
    .globl exec_test_boot_program_start
    .globl exec_test_boot_program_end
    .type exec_test_boot_program_start, @function
    .option push
    .option norelax

    .equ EXEC_DATA_BASE, 0x6000
    .equ PATH_BAD_MAGIC, EXEC_DATA_BASE + 0
    .equ PATH_TRUNCATED, EXEC_DATA_BASE + 32
    .equ PATH_OVERLAP, EXEC_DATA_BASE + 64
    .equ PATH_ZERO_PAGE, EXEC_DATA_BASE + 96
    .equ PATH_BAD_MACHINE, EXEC_DATA_BASE + 128
    .equ PATH_BAD_ENTRY, EXEC_DATA_BASE + 160
    .equ PATH_IO_ERROR, EXEC_DATA_BASE + 192
    .equ PATH_RELATIVE, EXEC_DATA_BASE + 224
    .equ PATH_GOOD, EXEC_DATA_BASE + 256
    .equ EXEC_ARGV, EXEC_DATA_BASE + 384
    .equ EXEC_TOO_MANY_ARGV, EXEC_DATA_BASE + 448
    .equ EXEC_MODE, EXEC_DATA_BASE + 640

    .equ SYS_EXIT, 2
    .equ SYS_EXEC, 4
    .equ SYS_REPORT, 116

    .macro exec_expect path, arguments, expected, stage
    li a0, \path
    li a1, \arguments
    li a7, SYS_EXEC
    ecall
    li t0, \expected
    bne a0, t0, .Lexec_boot_failure
    li a0, 0
    li a1, \stage
    li a7, SYS_REPORT
    ecall
    bnez a0, .Lexec_boot_failure
    .endm

exec_test_boot_program_start:
    li t0, EXEC_MODE
    ld t0, 0(t0)
    beqz t0, .Lexec_skip_oom
    exec_expect PATH_GOOD, EXEC_ARGV, -2, 1

.Lexec_skip_oom:
    exec_expect PATH_BAD_MAGIC, EXEC_ARGV, -1, 2
    exec_expect PATH_TRUNCATED, EXEC_ARGV, -4, 3
    exec_expect PATH_OVERLAP, EXEC_ARGV, -1, 4
    exec_expect PATH_ZERO_PAGE, EXEC_ARGV, -1, 5
    exec_expect PATH_BAD_MACHINE, EXEC_ARGV, -1, 6
    exec_expect PATH_BAD_ENTRY, EXEC_ARGV, -1, 7
    exec_expect PATH_IO_ERROR, EXEC_ARGV, -4, 8
    exec_expect PATH_RELATIVE, EXEC_ARGV, -1, 9
    exec_expect PATH_GOOD, EXEC_TOO_MANY_ARGV, -1, 10
    exec_expect PATH_GOOD, 0x7000, -6, 11

    li ra, 0x701
    li gp, 0x703
    li tp, 0x704
    li t0, 0x705
    li t1, 0x706
    li t2, 0x707
    li s0, 0x708
    li s1, 0x709
    li s2, 0x70a
    li s3, 0x70b
    li s4, 0x70c
    li s5, 0x70d
    li s6, 0x70e
    li s7, 0x70f
    li s8, 0x710
    li s9, 0x711
    li s10, 0x712
    li s11, 0x713
    li t3, 0x714
    li t4, 0x715
    li t5, 0x716
    li t6, 0x717
    li a2, 0x722
    li a3, 0x723
    li a4, 0x724
    li a5, 0x725
    li a6, 0x726
    li a0, PATH_GOOD
    li a1, EXEC_ARGV
    li a7, SYS_EXEC
    ecall

.Lexec_boot_failure:
    li a0, 2
    li a1, 0
    li a7, SYS_REPORT
    ecall
    li a0, 0x7f
    li a7, SYS_EXIT
    ecall
.Lexec_boot_hang:
    j .Lexec_boot_hang

exec_test_boot_program_end:
    .option pop
    .size exec_test_boot_program_start, \
        exec_test_boot_program_end - exec_test_boot_program_start

    .section .rodata.exec_target_program, "a", @progbits
    .balign 4096
    .globl exec_test_target_program_start
    .globl exec_test_target_program_end
    .type exec_test_target_program_start, @function
    .option push
    .option norelax

    .equ EXEC_TARGET_DATA, 0x12000
    .equ EXEC_STACK_BASE, 0x3fffffd000
    .equ EXEC_STACK_TOP, 0x3fffffe000

    .macro check_byte address, offset, value
    lbu t4, \offset(\address)
    li t5, \value
    bne t4, t5, .Lexec_target_failure
    .endm

exec_test_target_program_start:
    bnez ra, .Lexec_target_failure
    bnez gp, .Lexec_target_failure
    bnez tp, .Lexec_target_failure
    bnez t0, .Lexec_target_failure
    bnez t1, .Lexec_target_failure
    bnez t2, .Lexec_target_failure
    bnez s0, .Lexec_target_failure
    bnez s1, .Lexec_target_failure
    bnez s2, .Lexec_target_failure
    bnez s3, .Lexec_target_failure
    bnez s4, .Lexec_target_failure
    bnez s5, .Lexec_target_failure
    bnez s6, .Lexec_target_failure
    bnez s7, .Lexec_target_failure
    bnez s8, .Lexec_target_failure
    bnez s9, .Lexec_target_failure
    bnez s10, .Lexec_target_failure
    bnez s11, .Lexec_target_failure
    bnez t3, .Lexec_target_failure
    bnez t4, .Lexec_target_failure
    bnez t5, .Lexec_target_failure
    bnez t6, .Lexec_target_failure
    bnez a2, .Lexec_target_failure
    bnez a3, .Lexec_target_failure
    bnez a4, .Lexec_target_failure
    bnez a5, .Lexec_target_failure
    bnez a6, .Lexec_target_failure
    bnez a7, .Lexec_target_failure

    mv s0, a0
    mv s1, a1
    mv s2, sp
    li t0, 3
    bne s0, t0, .Lexec_target_failure
    andi t0, s2, 15
    bnez t0, .Lexec_target_failure
    li t0, EXEC_STACK_BASE
    bltu s1, t0, .Lexec_target_failure
    li t0, EXEC_STACK_TOP
    bgeu s1, t0, .Lexec_target_failure

    ld t3, 0(s1)
    beqz t3, .Lexec_target_failure
    check_byte t3, 0, 'e'
    check_byte t3, 1, 'x'
    check_byte t3, 2, 'e'
    check_byte t3, 3, 'c'
    check_byte t3, 4, '-'
    check_byte t3, 5, 'g'
    check_byte t3, 6, 'o'
    check_byte t3, 7, 'o'
    check_byte t3, 8, 'd'
    check_byte t3, 9, 0

    ld t3, 8(s1)
    check_byte t3, 0, 'a'
    check_byte t3, 1, 'l'
    check_byte t3, 2, 'p'
    check_byte t3, 3, 'h'
    check_byte t3, 4, 'a'
    check_byte t3, 5, 0

    ld t3, 16(s1)
    check_byte t3, 0, 'b'
    check_byte t3, 1, 'e'
    check_byte t3, 2, 't'
    check_byte t3, 3, 'a'
    check_byte t3, 4, 0
    ld t3, 24(s1)
    bnez t3, .Lexec_target_failure

    li t0, EXEC_TARGET_DATA
    ld t1, 0(t0)
    li t2, 0x1122334455667788
    bne t1, t2, .Lexec_target_failure
    ld t1, 8(t0)
    li t2, 0x8877665544332211
    bne t1, t2, .Lexec_target_failure
    ld t1, 16(t0)
    bnez t1, .Lexec_target_failure
    li t1, 0x55aa55aa55aa55aa
    sd t1, 32(t0)
    ld t2, 32(t0)
    bne t1, t2, .Lexec_target_failure

    li a0, 1
    mv a1, s0
    mv a2, s1
    mv a3, s2
    li a7, SYS_REPORT
    ecall
    bnez a0, .Lexec_target_failure
    li a0, 0x66
    li a7, SYS_EXIT
    ecall

.Lexec_target_failure:
    li a0, 2
    li a1, 0
    li a2, 0
    li a3, 0
    li a7, SYS_REPORT
    ecall
    li a0, 0x7f
    li a7, SYS_EXIT
    ecall
.Lexec_target_hang:
    j .Lexec_target_hang

exec_test_target_program_end:
    .option pop
    .size exec_test_target_program_start, \
        exec_test_target_program_end - exec_test_target_program_start
