#ifndef MINIRV_CORE_USERCOPY_H
#define MINIRV_CORE_USERCOPY_H

#include "../../base/types.h"

struct address_space;

i32 copy_from_user(struct address_space *space,
                   void *kernel_destination,
                   vaddr_t user_source,
                   usize length);

i32 copy_to_user(struct address_space *space,
                 vaddr_t user_destination,
                 const void *kernel_source,
                 usize length);

i32 copy_string_from_user(struct address_space *space,
                          char *kernel_destination,
                          vaddr_t user_source,
                          usize maximum_length);

#endif

