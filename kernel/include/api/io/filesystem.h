#ifndef MINIRV_IO_FILESYSTEM_H
#define MINIRV_IO_FILESYSTEM_H

#include "../../base/types.h"

struct vfs_file;

i32 vfs_open_kernel(const char *path,
                    struct vfs_file **result);

isize vfs_read_at(struct vfs_file *file,
                  void *kernel_buffer,
                  usize length,
                  u64 offset);

void vfs_close_kernel(struct vfs_file *file);

#endif

