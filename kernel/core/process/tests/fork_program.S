    .section .rodata.fork_program, "a", @progbits
    .balign 4096
    .globl fork_test_program_start
    .globl fork_test_program_end
    .type fork_test_program_start, @function
    .option push
    .option norelax

    .equ FORK_TEST_DATA_ADDRESS, 0x3000
    .equ FORK_TEST_SYSCALL_FORK, 110
    .equ FORK_TEST_SYSCALL_WAIT, 111
    .equ FORK_TEST_SYSCALL_REPORT, 112
    .equ FORK_TEST_SYSCALL_EXIT, 113

    .macro check_register register, expected
    li t0, \expected
    bne \register, t0, .Lfork_failure
    .endm

fork_test_program_start:
    li s1, 0x611
    mv s2, sp
    li s3, 0x633
    li s4, 0x644
    li s5, 0x655
    li s6, 0x666
    li s7, 0x677
    li s8, 0x688
    li s9, 0x699
    li s10, 0x6aa
    li s11, 0x6bb
    li gp, 0x730
    li tp, 0x740
    li ra, 0x750
    li t1, 0x761
    li t2, 0x762
    li t3, 0x763
    li t4, 0x764
    li t5, 0x765
    li t6, 0x766
    li a1, 0x771
    li a2, 0x772
    li a3, 0x773
    li a4, 0x774
    li a5, 0x775
    li a6, 0x776
    li a7, FORK_TEST_SYSCALL_FORK
    ecall
    mv s0, a0

    check_register s1, 0x611
    bne sp, s2, .Lfork_failure
    check_register s3, 0x633
    check_register s4, 0x644
    check_register s5, 0x655
    check_register s6, 0x666
    check_register s7, 0x677
    check_register s8, 0x688
    check_register s9, 0x699
    check_register s10, 0x6aa
    check_register s11, 0x6bb
    check_register gp, 0x730
    check_register tp, 0x740
    check_register ra, 0x750
    check_register t1, 0x761
    check_register t2, 0x762
    check_register t3, 0x763
    check_register t4, 0x764
    check_register t5, 0x765
    check_register t6, 0x766
    check_register a1, 0x771
    check_register a2, 0x772
    check_register a3, 0x773
    check_register a4, 0x774
    check_register a5, 0x775
    check_register a6, 0x776

    bltz s0, .Lfork_error
    beqz s0, .Lfork_child

.Lfork_parent:
    li s3, FORK_TEST_DATA_ADDRESS
    li t0, 0x1111222233334444
    sd t0, 0(s3)
    li a7, FORK_TEST_SYSCALL_WAIT
    ecall
    bne a0, s0, .Lfork_failure

    li a0, 2
    li a1, 0
    mv a2, s0
    li a7, FORK_TEST_SYSCALL_REPORT
    ecall
    bnez a0, .Lfork_failure

    li a0, 0x41
    li a7, FORK_TEST_SYSCALL_EXIT
    ecall
    j .Lfork_failure

.Lfork_child:
    li s3, FORK_TEST_DATA_ADDRESS
    li t0, 0x5555666677778888
    sd t0, 0(s3)

    li a0, 1
    li a1, 0
    li a2, 0
    li a7, FORK_TEST_SYSCALL_REPORT
    ecall
    bnez a0, .Lfork_failure

    li a0, 0x23
    li a7, FORK_TEST_SYSCALL_EXIT
    ecall
    j .Lfork_failure

.Lfork_error:
    mv s4, s0
    li a0, 3
    mv a1, s4
    li a2, 0
    li a7, FORK_TEST_SYSCALL_REPORT
    ecall
    bnez a0, .Lfork_failure

    li a0, 0x51
    li a7, FORK_TEST_SYSCALL_EXIT
    ecall
    j .Lfork_failure

.Lfork_failure:
    li a0, 4
    li a1, 0
    li a2, 0
    li a7, FORK_TEST_SYSCALL_REPORT
    ecall
    li a0, 0x7f
    li a7, FORK_TEST_SYSCALL_EXIT
    ecall
.Lfork_hang:
    j .Lfork_hang

fork_test_program_end:
    .option pop
    .size fork_test_program_start, \
        fork_test_program_end - fork_test_program_start
