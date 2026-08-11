#ifndef MOCK_MEMORY_H
#define MOCK_MEMORY_H

#include "../../../kernel/include/base/types.h"

extern i32 mock_memory_fail_allocations;
extern u32 mock_memory_allocated_pages;

void mock_memory_reset(void);

#endif
