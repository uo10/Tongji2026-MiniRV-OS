#ifndef MINIRV_PROCESS_IO_INTERNAL_H
#define MINIRV_PROCESS_IO_INTERNAL_H

#include "../../include/api/core/sync.h"
#include "../../include/api/io/process_io.h"
#include "../../include/base/constants.h"
#include "../../include/base/types.h"

struct minirv_inode;

struct process_io
{
    struct spinlock lock;
    struct vfs_file *files[MINIRV_MAX_OPEN_FILES_PER_PROCESS];
    struct minirv_inode *cwd;
    i32 active;
};

file_descriptor_t process_io_duplicate_file(
    struct process_io *io,
    file_descriptor_t descriptor);

i32 process_io_install_pair(
    struct process_io *io,
    struct vfs_file *first,
    struct vfs_file *second,
    file_descriptor_t descriptors[2]);

i32 process_io_acquire_cwd(
    struct process_io *io,
    struct minirv_inode **result);

/* 成功时 io 接管 new_cwd 引用；失败时调用方仍持有。 */
i32 process_io_replace_cwd(
    struct process_io *io,
    struct minirv_inode *new_cwd);

#endif
