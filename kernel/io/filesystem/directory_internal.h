#ifndef MINIRV_DIRECTORY_INTERNAL_H
#define MINIRV_DIRECTORY_INTERNAL_H

#include "../../include/base/types.h"
#include "inode_internal.h"

struct directory_entry_info
{
    u32 inode_number;
    usize name_length;
    char name[MINIRV_FS_NAME_MAX];
};

/*
 * 所有输入 inode 均由调用方持有引用且当前未锁定。
 * lookup/remove 成功时通过 result 返回一个新引用，调用方负责 inode_put。
 * 本模块只管理目录项，不修改 link_count，也不回收 inode。
 */
i32 directory_lookup(
    struct minirv_inode *directory,
    const char *name,
    usize name_length,
    struct minirv_inode **result);

i32 directory_insert(
    struct minirv_inode *directory,
    const char *name,
    usize name_length,
    struct minirv_inode *target);

i32 directory_remove(
    struct minirv_inode *directory,
    const char *name,
    usize name_length,
    struct minirv_inode **result);

i32 directory_is_empty(
    struct minirv_inode *directory,
    i32 *empty);

i32 directory_initialize(
    struct minirv_inode *directory,
    struct minirv_inode *parent);

/* 返回 1 表示写出一项，0 表示枚举结束，负数表示错误。 */
i32 directory_enumerate(
    struct minirv_inode *directory,
    u32 visible_index,
    struct directory_entry_info *result);

#endif
