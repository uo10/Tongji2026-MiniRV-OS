#include "../../kernel/include/base/types.h"
#include "../../kernel/include/base/constants.h"
#include "../../kernel/include/base/error.h"

#include "../../kernel/include/api/core/memory.h"
#include "../../kernel/include/api/core/usercopy.h"
#include "../../kernel/include/api/core/sync.h"
#include "../../kernel/include/api/core/process.h"
#include "../../kernel/include/api/core/scheduler.h"
#include "../../kernel/include/api/core/trap.h"
#include "../../kernel/include/api/core/syscall.h"

#include "../../kernel/include/api/io/console.h"
#include "../../kernel/include/api/io/storage.h"
#include "../../kernel/include/api/io/filesystem.h"
#include "../../kernel/include/api/io/process_io.h"
#include "../../kernel/include/api/io/file_syscalls.h"

#include "../../kernel/io/filesystem/fs_format.h"

#include "../../user/include/syscall_ids.h"
#include "../../user/include/file.h"
#include "../../user/include/process_info.h"
#include "../../user/include/system_info.h"
#include "../../user/include/limits.h"
#include "../../user/include/runtime.h"

_Static_assert(MINIRV_SYS_PS == 16,
               "ps syscall ABI number changed");
_Static_assert(MINIRV_SYS_MEMSTAT == 17,
               "memstat syscall ABI number changed");
_Static_assert(MINIRV_SYS_KILL == 18,
               "kill syscall ABI number changed");
_Static_assert(MINIRV_SYS_READDIR == 19,
               "readdir syscall ABI number changed");
_Static_assert(
    _Generic(&uart_handle_interrupt,
             void (*)(void): 1,
             default: 0),
    "uart interrupt handler signature changed");

int main(void)
{
  return 0;
}
