#include <stdlib.h>

#include "../../../kernel/include/base/constants.h"
#include "../../../kernel/include/base/types.h"
#include "mock_memory.h"

i32 mock_memory_fail_allocations;
u32 mock_memory_allocated_pages;

void mock_memory_reset(void)
{
    mock_memory_fail_allocations = 0;
    mock_memory_allocated_pages = 0U;
}

void *page_alloc(void)
{
    void *page;

    if (mock_memory_fail_allocations != 0)
    {
        return 0;
    }
    page = calloc(1U, (size_t)MINIRV_PAGE_SIZE);
    if (page != 0)
    {
        mock_memory_allocated_pages++;
    }
    return page;
}

void page_free(void *page)
{
    if (page != 0)
    {
        free(page);
        if (mock_memory_allocated_pages != 0U)
        {
            mock_memory_allocated_pages--;
        }
    }
}
