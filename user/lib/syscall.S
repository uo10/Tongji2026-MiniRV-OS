    .section .text
    .globl minirv_syscall6
    .type minirv_syscall6, @function
minirv_syscall6:
    mv a7, a0
    mv a0, a1
    mv a1, a2
    mv a2, a3
    mv a3, a4
    mv a4, a5
    mv a5, a6
    ecall
    ret
    .size minirv_syscall6, .-minirv_syscall6
