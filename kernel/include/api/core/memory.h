#ifndef MINIRV_CORE_MEMORY_H
#define MINIRV_CORE_MEMORY_H

#include "../../base/types.h"

struct address_space;

void memory_system_init(void);

void *page_alloc(void);
void page_free(void *page);

u64 memory_total_pages(void);
u64 memory_free_pages(void);

struct address_space *address_space_create(void);
void address_space_destroy(struct address_space *space);

#endif

