#ifndef MINIRV_FILE_INTERNAL_H
#define MINIRV_FILE_INTERNAL_H

#include "../../include/api/core/sync.h"
#include "../../include/api/io/filesystem.h"
#include "../../include/base/types.h"
#include "../../../user/include/file.h"
#include "inode_internal.h"

#define MINIRV_FILE_TABLE_COUNT 64U

struct minirv_pipe;

enum minirv_file_kind
{
    MINIRV_FILE_NONE = 0,
    MINIRV_FILE_INODE = 1,
    MINIRV_FILE_CONSOLE = 2,
    MINIRV_FILE_PIPE_READER = 3,
    MINIRV_FILE_PIPE_WRITER = 4,
    MINIRV_FILE_CLOSING = 5
};

struct vfs_file
{
    u32 reference_count;
    i32 kind;
    i32 readable;
    i32 writable;
    u64 offset;
    struct sleeplock io_lock;
    struct minirv_inode *inode;
    struct minirv_pipe *pipe;
};

i32 vfs_file_system_init(void);
i32 vfs_file_duplicate(struct vfs_file *file);
void vfs_file_close(struct vfs_file *file);

i32 vfs_file_from_inode(
    struct minirv_inode *inode,
    i32 readable,
    i32 writable,
    struct vfs_file **result);

i32 vfs_file_get_console(
    i32 readable,
    struct vfs_file **result);

i32 vfs_file_create_pipe(
    struct vfs_file **reader,
    struct vfs_file **writer);

isize vfs_file_read(
    struct vfs_file *file,
    void *buffer,
    usize length);

isize vfs_file_write(
    struct vfs_file *file,
    const void *buffer,
    usize length);

i32 vfs_file_stat(
    struct vfs_file *file,
    struct minirv_file_stat *status);

#endif
