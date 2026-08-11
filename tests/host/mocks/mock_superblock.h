#ifndef MINIRV_TEST_MOCK_SUPERBLOCK_H
#define MINIRV_TEST_MOCK_SUPERBLOCK_H

#include "../../../kernel/io/filesystem/fs_format.h"

void mock_superblock_set(
    const struct minirv_superblock *superblock);
void mock_superblock_clear(void);

#endif
