    .section .text.start
    .globl _start
    .type _start, @function
_start:
    call main
    tail minirv_exit
    .size _start, .-_start
