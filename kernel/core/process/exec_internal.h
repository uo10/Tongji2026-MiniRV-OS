#ifndef MINIRV_CORE_PROCESS_EXEC_INTERNAL_H
#define MINIRV_CORE_PROCESS_EXEC_INTERNAL_H

#include "../../include/base/types.h"

struct address_space;

struct process_user_image {
  struct address_space *space;
  vaddr_t entry_address;
  vaddr_t stack_pointer;
  vaddr_t argument_vector;
  u32 argument_count;
};

i32 process_user_image_load_kernel(
    const char *path,
    const char *const arguments[],
    struct process_user_image *image);

void process_user_image_destroy(
    struct process_user_image *image);

i64 process_exec_syscall(void);
i32 process_syscalls_register(void);

#endif
