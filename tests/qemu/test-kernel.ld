/*
 * test-kernel.ld — QEMU 测试专用链接脚本
 *
 * 仅用于 MINIRV_CONSOLE_POLL_TEST 测试内核。
 * 不替代 boot/ 下的正式链接脚本。
 *
 * QEMU virt 机器将内核加载到 0x80000000，
 * 入口点为 _start。
 */
OUTPUT_ARCH("riscv")
ENTRY(_start)

SECTIONS
{
    . = 0x80000000;

    .text : {
        *(.text.init)
        *(.text .text.*)
    }

    .rodata : {
        *(.rodata .rodata.*)
    }

    .data : {
        *(.data .data.*)
    }

    .bss : {
        _bss_start = .;
        *(.bss .bss.*)
        *(COMMON)
        _bss_end = .;
    }

    /* 测试内核不需要完整内核数据段，省略其他 section */
}
