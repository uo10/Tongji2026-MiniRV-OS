#ifndef MINIRV_NAMESPACE_INTERNAL_H
#define MINIRV_NAMESPACE_INTERNAL_H

#include "../../include/api/io/filesystem.h"
#include "../../include/base/types.h"
#include "inode_internal.h"

struct minirv_directory_entry;

i32 namespace_system_init(void);

i32 namespace_open(
    struct minirv_inode *cwd,
    const char *path,
    usize path_length,
    i32 flags,
    struct vfs_file **result);

i32 namespace_create(
    struct minirv_inode *cwd,
    const char *path,
    usize path_length,
    struct vfs_file **result);

i32 namespace_mkdir(
    struct minirv_inode *cwd,
    const char *path,
    usize path_length);

i32 namespace_unlink(
    struct minirv_inode *cwd,
    const char *path,
    usize path_length);

i32 namespace_resolve_directory(
    struct minirv_inode *cwd,
    const char *path,
    usize path_length,
    struct minirv_inode **result);

i32 namespace_readdir(
    struct minirv_inode *cwd,
    const char *path,
    usize path_length,
    u32 visible_index,
    struct minirv_directory_entry *result);

#endif
