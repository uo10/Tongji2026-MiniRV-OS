#ifndef MINIRV_IO_PROCESS_IO_H
#define MINIRV_IO_PROCESS_IO_H

#include "../../base/types.h"

struct process_io;
struct vfs_file;

struct process_io *process_io_create(void);

struct process_io *process_io_clone(
    const struct process_io *source);

void process_io_destroy(struct process_io *io);

file_descriptor_t process_io_install_file(
    struct process_io *io,
    struct vfs_file *file);

struct vfs_file *process_io_acquire_file(
    struct process_io *io,
    file_descriptor_t descriptor);

i32 process_io_close_file(
    struct process_io *io,
    file_descriptor_t descriptor);

#endif
