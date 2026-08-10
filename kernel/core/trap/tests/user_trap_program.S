    .section .rodata.user_trap_program, "a", @progbits
    .balign 4096
    .globl user_trap_program_start
    .globl user_trap_program_end
    .globl user_trap_illegal_program
    .type user_trap_program_start, @function
    .option push
    .option norelax

    .macro check_register register, expected
    li t0, \expected
    bne \register, t0, .Luser_failure
    .endm

user_trap_program_start:
    mv s2, a0
    li s0, 0x110
    li s1, 0x111
    li s3, 0x113
    li s4, 0x114
    li s5, 0x115
    li s6, 0
    li s7, 0x117
    li s8, 0x118
    li s9, 0x119
    li s10, 0x11a
    li s11, 0x11b
    li gp, 0x330
    li tp, 0x440
    li ra, 0x550
    li t3, 0x660
    li t4, 0x770
    li t5, 0x880
    li t6, 0x990

    li a7, 127
    ecall
    li t0, -9
    bne a0, t0, .Luser_failure

.Lyield_loop:
    mv a0, s2
    mv a1, s6
    li a7, 120
    ecall

    slli t0, s2, 8
    or t0, t0, s6
    bne a0, t0, .Luser_failure
    check_register s0, 0x110
    check_register s1, 0x111
    check_register s3, 0x113
    check_register s4, 0x114
    check_register s5, 0x115
    check_register s7, 0x117
    check_register s8, 0x118
    check_register s9, 0x119
    check_register s10, 0x11a
    check_register s11, 0x11b
    check_register gp, 0x330
    check_register tp, 0x440
    check_register ra, 0x550
    check_register t3, 0x660
    check_register t4, 0x770
    check_register t5, 0x880
    check_register t6, 0x990

    beqz s2, .Luser_exit
    addi s6, s6, 1
    li t0, 8
    bltu s6, t0, .Lyield_loop

    li a0, 1
    li a1, 2
    li a2, 3
    li a3, 4
    li a4, 5
    li a5, 6
    li a7, 121
    ecall
    li t0, 21
    bne a0, t0, .Luser_failure
    check_register s0, 0x110
    check_register s1, 0x111
    check_register gp, 0x330
    check_register tp, 0x440
    check_register ra, 0x550

.Luser_exit:
    addi a0, s2, 0x40
    li a7, 122
    ecall
    j .Luser_failure

.Luser_failure:
    addi a0, s2, 0x100
    li a7, 122
    ecall
.Luser_hang:
    j .Luser_hang

    .balign 4
user_trap_illegal_program:
    .word 0
    j user_trap_illegal_program

user_trap_program_end:
    .option pop
    .size user_trap_program_start, \
        user_trap_program_end - user_trap_program_start
