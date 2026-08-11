#include "../../include/api/core/memory.h"
#include "../../include/api/core/sync.h"
#include "../../include/api/io/process_io.h"
#include "../../include/base/constants.h"
#include "../../include/base/error.h"
#include "../../include/base/types.h"
#include "../filesystem/file_internal.h"
#include "../filesystem/fs_format.h"
#include "../filesystem/inode_internal.h"
#include "process_io_internal.h"

_Static_assert(
    sizeof(struct process_io) <= MINIRV_PAGE_SIZE,
    "process_io must fit in one page");

static void process_io_zero(void *destination, usize length)
{
    u8 *bytes;
    usize index;

    bytes = (u8 *)destination;
    for (index = 0U; index < length; index++)
    {
        bytes[index] = 0U;
    }
}

static void process_io_release_partial(struct process_io *io)
{
    u32 index;

    if (io == 0)
    {
        return;
    }
    for (
        index = 0U;
        index < MINIRV_MAX_OPEN_FILES_PER_PROCESS;
        index++)
    {
        if (io->files[index] != 0)
        {
            vfs_file_close(io->files[index]);
            io->files[index] = 0;
        }
    }
    if (io->cwd != 0)
    {
        (void)inode_put(io->cwd);
        io->cwd = 0;
    }
    page_free(io);
}

struct process_io *process_io_create(void)
{
    struct process_io *io;
    struct vfs_file *input;
    struct vfs_file *output;
    i32 status;

    io = (struct process_io *)page_alloc();
    if (io == 0)
    {
        return 0;
    }
    process_io_zero(io, MINIRV_PAGE_SIZE);
    spinlock_init(&io->lock, "process-io");

    status = inode_get(MINIRV_FS_ROOT_INODE, &io->cwd);
    if (status < 0)
    {
        process_io_release_partial(io);
        return 0;
    }
    status = vfs_file_get_console(1, &input);
    if (status < 0)
    {
        process_io_release_partial(io);
        return 0;
    }
    io->files[0] = input;
    status = vfs_file_get_console(0, &output);
    if (status < 0)
    {
        process_io_release_partial(io);
        return 0;
    }
    io->files[1] = output;
    status = vfs_file_duplicate(output);
    if (status < 0)
    {
        process_io_release_partial(io);
        return 0;
    }
    io->files[2] = output;
    io->active = 1;
    return io;
}

struct process_io *process_io_clone(
    const struct process_io *source)
{
    struct process_io *clone;
    struct process_io *mutable_source;
    u32 index;
    i32 status;

    if (source == 0)
    {
        return 0;
    }
    clone = (struct process_io *)page_alloc();
    if (clone == 0)
    {
        return 0;
    }
    process_io_zero(clone, MINIRV_PAGE_SIZE);
    spinlock_init(&clone->lock, "process-io");

    mutable_source = (struct process_io *)source;
    spinlock_acquire(&mutable_source->lock);
    if (source->active == 0 || source->cwd == 0)
    {
        spinlock_release(&mutable_source->lock);
        process_io_release_partial(clone);
        return 0;
    }
    status = inode_duplicate(source->cwd);
    if (status == MINIRV_OK)
    {
        clone->cwd = source->cwd;
    }
    for (
        index = 0U;
        status == MINIRV_OK &&
            index < MINIRV_MAX_OPEN_FILES_PER_PROCESS;
        index++)
    {
        if (source->files[index] != 0)
        {
            status = vfs_file_duplicate(source->files[index]);
            if (status == MINIRV_OK)
            {
                clone->files[index] = source->files[index];
            }
        }
    }
    spinlock_release(&mutable_source->lock);
    if (status < 0)
    {
        process_io_release_partial(clone);
        return 0;
    }
    clone->active = 1;
    return clone;
}

void process_io_destroy(struct process_io *io)
{
    struct vfs_file *files[MINIRV_MAX_OPEN_FILES_PER_PROCESS];
    struct minirv_inode *cwd;
    u32 index;

    if (io == 0)
    {
        return;
    }
    process_io_zero(files, sizeof(files));
    cwd = 0;

    spinlock_acquire(&io->lock);
    if (io->active == 0)
    {
        spinlock_release(&io->lock);
        return;
    }
    io->active = 0;
    cwd = io->cwd;
    io->cwd = 0;
    for (
        index = 0U;
        index < MINIRV_MAX_OPEN_FILES_PER_PROCESS;
        index++)
    {
        files[index] = io->files[index];
        io->files[index] = 0;
    }
    spinlock_release(&io->lock);

    for (
        index = 0U;
        index < MINIRV_MAX_OPEN_FILES_PER_PROCESS;
        index++)
    {
        if (files[index] != 0)
        {
            vfs_file_close(files[index]);
        }
    }
    if (cwd != 0)
    {
        (void)inode_put(cwd);
    }
    page_free(io);
}

file_descriptor_t process_io_install_file(
    struct process_io *io,
    struct vfs_file *file)
{
    u32 index;

    if (io == 0 || file == 0)
    {
        return MINIRV_EINVAL;
    }
    spinlock_acquire(&io->lock);
    if (io->active == 0)
    {
        spinlock_release(&io->lock);
        return MINIRV_EINVAL;
    }
    for (
        index = 0U;
        index < MINIRV_MAX_OPEN_FILES_PER_PROCESS;
        index++)
    {
        if (io->files[index] == 0)
        {
            io->files[index] = file;
            spinlock_release(&io->lock);
            return (file_descriptor_t)index;
        }
    }
    spinlock_release(&io->lock);
    return MINIRV_EMFILE;
}

struct vfs_file *process_io_acquire_file(
    struct process_io *io,
    file_descriptor_t descriptor)
{
    struct vfs_file *file;

    if (
        io == 0 ||
        descriptor < 0 ||
        descriptor >= MINIRV_MAX_OPEN_FILES_PER_PROCESS)
    {
        return 0;
    }
    spinlock_acquire(&io->lock);
    file = io->active != 0 ? io->files[descriptor] : 0;
    if (
        file == 0 ||
        vfs_file_duplicate(file) < 0)
    {
        spinlock_release(&io->lock);
        return 0;
    }
    spinlock_release(&io->lock);
    return file;
}

i32 process_io_close_file(
    struct process_io *io,
    file_descriptor_t descriptor)
{
    struct vfs_file *file;

    if (
        io == 0 ||
        descriptor < 0 ||
        descriptor >= MINIRV_MAX_OPEN_FILES_PER_PROCESS)
    {
        return MINIRV_EBADF;
    }
    spinlock_acquire(&io->lock);
    if (io->active == 0 || io->files[descriptor] == 0)
    {
        spinlock_release(&io->lock);
        return MINIRV_EBADF;
    }
    file = io->files[descriptor];
    io->files[descriptor] = 0;
    spinlock_release(&io->lock);
    vfs_file_close(file);
    return MINIRV_OK;
}

file_descriptor_t process_io_duplicate_file(
    struct process_io *io,
    file_descriptor_t descriptor)
{
    struct vfs_file *file;
    file_descriptor_t result;

    file = process_io_acquire_file(io, descriptor);
    if (file == 0)
    {
        return MINIRV_EBADF;
    }
    result = process_io_install_file(io, file);
    if (result < 0)
    {
        vfs_file_close(file);
    }
    return result;
}

i32 process_io_install_pair(
    struct process_io *io,
    struct vfs_file *first,
    struct vfs_file *second,
    file_descriptor_t descriptors[2])
{
    i32 first_slot;
    i32 second_slot;
    u32 index;

    if (
        io == 0 || first == 0 || second == 0 || descriptors == 0)
    {
        return MINIRV_EINVAL;
    }
    first_slot = -1;
    second_slot = -1;
    spinlock_acquire(&io->lock);
    if (io->active == 0)
    {
        spinlock_release(&io->lock);
        return MINIRV_EINVAL;
    }
    for (
        index = 0U;
        index < MINIRV_MAX_OPEN_FILES_PER_PROCESS;
        index++)
    {
        if (io->files[index] == 0)
        {
            if (first_slot < 0)
            {
                first_slot = (i32)index;
            }
            else
            {
                second_slot = (i32)index;
                break;
            }
        }
    }
    if (second_slot < 0)
    {
        spinlock_release(&io->lock);
        return MINIRV_EMFILE;
    }
    io->files[first_slot] = first;
    io->files[second_slot] = second;
    spinlock_release(&io->lock);
    descriptors[0] = first_slot;
    descriptors[1] = second_slot;
    return MINIRV_OK;
}

i32 process_io_acquire_cwd(
    struct process_io *io,
    struct minirv_inode **result)
{
    i32 status;

    if (io == 0 || result == 0)
    {
        return MINIRV_EINVAL;
    }
    spinlock_acquire(&io->lock);
    if (io->active == 0 || io->cwd == 0)
    {
        spinlock_release(&io->lock);
        return MINIRV_EINVAL;
    }
    status = inode_duplicate(io->cwd);
    if (status == MINIRV_OK)
    {
        *result = io->cwd;
    }
    spinlock_release(&io->lock);
    return status;
}

i32 process_io_replace_cwd(
    struct process_io *io,
    struct minirv_inode *new_cwd)
{
    struct minirv_inode *old_cwd;

    if (io == 0 || new_cwd == 0)
    {
        return MINIRV_EINVAL;
    }
    spinlock_acquire(&io->lock);
    if (io->active == 0)
    {
        spinlock_release(&io->lock);
        return MINIRV_EINVAL;
    }
    old_cwd = io->cwd;
    io->cwd = new_cwd;
    spinlock_release(&io->lock);
    if (old_cwd != 0)
    {
        (void)inode_put(old_cwd);
    }
    return MINIRV_OK;
}
