#ifndef MINIRV_PATH_INTERNAL_H
#define MINIRV_PATH_INTERNAL_H

#include "../../include/base/types.h"
#include "fs_format.h"
#include "inode_internal.h"

/*
 * 解析显式长度的内核路径。路径内容最多为
 * MINIRV_MAX_PATH_LENGTH - 1 字节，且不得包含 '\0'。
 *
 * 相对路径从 start 开始，调用方必须持有 start 的引用；
 * 绝对路径忽略 start，从根 inode 开始。成功时 result 获得一个新
 * inode 引用，调用方负责 inode_put。所有输入 inode 均须处于未锁定状态。
 */
i32 path_resolve(
    struct minirv_inode *start,
    const char *path,
    usize path_length,
    struct minirv_inode **result);

/*
 * 解析路径中最后一个组件之前的父目录。
 *
 * 成功时 parent 获得一个新 inode 引用；name 被零填充后保存最后一个
 * 组件，name_length 返回其精确长度。trailing_slash 表示原路径是否以
 * '/' 结尾，供 create/unlink 等上层操作保留目录语义。
 */
i32 path_resolve_parent(
    struct minirv_inode *start,
    const char *path,
    usize path_length,
    struct minirv_inode **parent,
    char name[MINIRV_FS_NAME_MAX],
    usize *name_length,
    i32 *trailing_slash);

#endif
