#include "../../../kernel/io/filesystem/superblock_internal.h"
#include "mock_superblock.h"

static struct minirv_superblock mock_superblock;
static i32 mock_superblock_available;

void mock_superblock_set(
    const struct minirv_superblock *superblock)
{
    if (superblock != 0)
    {
        mock_superblock = *superblock;
        mock_superblock_available = 1;
    }
}

void mock_superblock_clear(void)
{
    mock_superblock_available = 0;
}

const struct minirv_superblock *
filesystem_get_superblock(void)
{
    if (mock_superblock_available == 0)
    {
        return 0;
    }

    return &mock_superblock;
}
