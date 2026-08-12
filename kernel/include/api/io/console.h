#ifndef MINIRV_IO_CONSOLE_H
#define MINIRV_IO_CONSOLE_H

#include "../../base/types.h"

void uart_init_early(void);
void uart_put_char(i32 character);
void uart_handle_interrupt(void);

void console_system_init(void);

isize console_read(vaddr_t user_destination,
                   usize length);

isize console_write(vaddr_t user_source,
                    usize length);

#endif

