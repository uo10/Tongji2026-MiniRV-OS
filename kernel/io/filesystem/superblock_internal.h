#ifndef MINIRV_SUPERBLOCK_INTERNAL_H
#define MINIRV_SUPERBLOCK_INTERNAL_H

#include "fs_format.h"

/*
 * 从根块设备加载并校验超级块。
 */
i32 filesystem_load_superblock(void);

/*
 * 返回已经加载的超级块。
 *
 * 在 filesystem_load_superblock 成功之前不得调用。
 */
const struct minirv_superblock *
filesystem_get_superblock(void);

#endif