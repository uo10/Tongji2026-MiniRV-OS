#ifndef MINIRV_BOOT_LINKER_SYMBOLS_H
#define MINIRV_BOOT_LINKER_SYMBOLS_H

#include "../../kernel/include/base/types.h"

extern u8 __kernel_start[];
extern u8 __kernel_end[];
extern u8 __boot_stack_bottom[];
extern u8 __text_start[];
extern u8 __text_end[];
extern u8 __trampoline_start[];
extern u8 __trampoline_code_end[];
extern u8 __trampoline_end[];
extern u8 __rodata_start[];
extern u8 __rodata_end[];
extern u8 __data_start[];
extern u8 __data_end[];
extern u8 __bss_start[];
extern u8 __bss_end[];

#endif
