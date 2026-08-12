    .section .rodata.process_kill_program, "a", @progbits
    .balign 4096
    .globl process_kill_test_program_start
    .globl process_kill_test_program_end
    .type process_kill_test_program_start, @function
    .option push
    .option norelax

    .equ MINIRV_SYS_EXIT, 2
    .equ MINIRV_SYS_KILL, 18
    .equ KILL_TEST_SYSCALL_REPORT, 118
    .equ KILL_TEST_SYSCALL_SLEEP, 119
    .equ KILL_TEST_SYSCALL_WAIT_READY, 120
    .equ KILL_TEST_SYSCALL_FAILURE, 121

    .equ KILL_TEST_ROLE_CONTROLLER, 1
    .equ KILL_TEST_ROLE_SLEEPER, 2
    .equ KILL_TEST_ROLE_RUNNER, 3
    .equ KILL_TEST_ROLE_ZOMBIE, 4

    .macro kill_expect target, expected
    mv a0, \target
    li a7, MINIRV_SYS_KILL
    ecall
    li t0, \expected
    bne a0, t0, .Lkill_failure
    .endm

process_kill_test_program_start:
    li t0, KILL_TEST_ROLE_CONTROLLER
    beq a0, t0, .Lkill_controller
    li t0, KILL_TEST_ROLE_SLEEPER
    beq a0, t0, .Lkill_sleeper
    li t0, KILL_TEST_ROLE_RUNNER
    beq a0, t0, .Lkill_runner
    li t0, KILL_TEST_ROLE_ZOMBIE
    beq a0, t0, .Lkill_zombie
    j .Lkill_failure

.Lkill_controller:
    mv s0, a1
    mv s1, a2
    mv s2, a3
    mv s3, a4

    li a7, KILL_TEST_SYSCALL_WAIT_READY
    ecall
    bnez a0, .Lkill_failure

    kill_expect s1, 0

    li t1, 0
    kill_expect t1, -1

    li t1, 0x7fffffff
    kill_expect t1, -3

    li t1, 1
    kill_expect t1, -5

    kill_expect s2, -3
    kill_expect s0, 0

    mv a0, s3
    li a7, MINIRV_SYS_KILL
    ecall
    j .Lkill_failure

.Lkill_sleeper:
    li a7, KILL_TEST_SYSCALL_SLEEP
    ecall
    j .Lkill_failure

.Lkill_runner:
    li a0, KILL_TEST_ROLE_RUNNER
    li a7, KILL_TEST_SYSCALL_REPORT
    ecall
    bnez a0, .Lkill_failure
.Lkill_runner_loop:
    addi t0, t0, 1
    j .Lkill_runner_loop

.Lkill_zombie:
    li a0, 0x704
    li a7, MINIRV_SYS_EXIT
    ecall
    j .Lkill_failure

.Lkill_failure:
    li a7, KILL_TEST_SYSCALL_FAILURE
    ecall
.Lkill_hang:
    j .Lkill_hang

process_kill_test_program_end:
    .option pop
    .size process_kill_test_program_start, \
        process_kill_test_program_end - \
        process_kill_test_program_start
