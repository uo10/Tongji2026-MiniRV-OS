#include "../../include/api/core/sync.h"
#include "../../include/base/error.h"
#include "../../include/base/types.h"
#include "../buffer_cache/buffer_cache_internal.h"
#include "../console/console_internal.h"
#include "../fs_journal/journal_internal.h"
#include "file_internal.h"
#include "fs_format.h"
#include "inode_internal.h"
#include "namespace_internal.h"
#include "pipe_internal.h"

struct minirv_file_table
{
    struct spinlock lock;
    struct vfs_file entries[MINIRV_FILE_TABLE_COUNT];
    i32 initialized;
};

static struct minirv_file_table file_table;
static struct vfs_file *console_input;
static struct vfs_file *console_output;

static void file_zero(void *destination, usize length)
{
    u8 *bytes;
    usize index;

    bytes = (u8 *)destination;
    for (index = 0U; index < length; index++)
    {
        bytes[index] = 0U;
    }
}

static i32 file_pointer_is_valid(const struct vfs_file *file)
{
    u32 index;

    if (file == 0)
    {
        return 0;
    }
    for (index = 0U; index < MINIRV_FILE_TABLE_COUNT; index++)
    {
        if (file == &file_table.entries[index])
        {
            return 1;
        }
    }
    return 0;
}

static i32 file_allocate(
    i32 kind,
    i32 readable,
    i32 writable,
    struct minirv_inode *inode,
    struct minirv_pipe *pipe,
    struct vfs_file **result)
{
    struct vfs_file *file;
    u32 index;

    if (
        result == 0 ||
        file_table.initialized == 0)
    {
        return file_table.initialized == 0
            ? MINIRV_EAGAIN
            : MINIRV_EINVAL;
    }

    spinlock_acquire(&file_table.lock);
    for (index = 0U; index < MINIRV_FILE_TABLE_COUNT; index++)
    {
        file = &file_table.entries[index];
        if (file->kind == MINIRV_FILE_NONE)
        {
            file->reference_count = 1U;
            file->kind = kind;
            file->readable = readable != 0;
            file->writable = writable != 0;
            file->offset = 0U;
            file->inode = inode;
            file->pipe = pipe;
            spinlock_release(&file_table.lock);
            *result = file;
            return MINIRV_OK;
        }
    }
    spinlock_release(&file_table.lock);
    return MINIRV_ENFILE;
}

i32 vfs_file_system_init(void)
{
    struct vfs_file *file;
    u32 index;
    i32 status;

    if (file_table.initialized != 0)
    {
        return MINIRV_OK;
    }
    file_zero(&file_table, sizeof(file_table));
    spinlock_init(&file_table.lock, "file-table");
    for (index = 0U; index < MINIRV_FILE_TABLE_COUNT; index++)
    {
        sleeplock_init(&file_table.entries[index].io_lock, "file-io");
    }
    file_table.initialized = 1;

    status = pipe_system_init();
    if (status < 0)
    {
        file_table.initialized = 0;
        return status;
    }
    status = namespace_system_init();
    if (status < 0)
    {
        file_table.initialized = 0;
        return status;
    }

    status = file_allocate(
        MINIRV_FILE_CONSOLE, 1, 0, 0, 0, &file);
    if (status < 0)
    {
        return status;
    }
    console_input = file;
    status = file_allocate(
        MINIRV_FILE_CONSOLE, 0, 1, 0, 0, &file);
    if (status < 0)
    {
        return status;
    }
    console_output = file;
    return MINIRV_OK;
}

i32 vfs_file_duplicate(struct vfs_file *file)
{
    if (file_pointer_is_valid(file) == 0)
    {
        return MINIRV_EINVAL;
    }

    spinlock_acquire(&file_table.lock);
    if (
        file->reference_count == 0U ||
        file->kind == MINIRV_FILE_NONE ||
        file->kind == MINIRV_FILE_CLOSING)
    {
        spinlock_release(&file_table.lock);
        return MINIRV_EINVAL;
    }
    file->reference_count++;
    spinlock_release(&file_table.lock);
    return MINIRV_OK;
}

void vfs_file_close(struct vfs_file *file)
{
    struct minirv_inode *inode;
    struct minirv_pipe *pipe;
    i32 kind;
    i32 writable;

    if (file_pointer_is_valid(file) == 0)
    {
        return;
    }

    inode = 0;
    pipe = 0;
    kind = MINIRV_FILE_NONE;
    writable = 0;
    spinlock_acquire(&file_table.lock);
    if (file->reference_count == 0U)
    {
        spinlock_release(&file_table.lock);
        return;
    }
    file->reference_count--;
    if (file->reference_count != 0U)
    {
        spinlock_release(&file_table.lock);
        return;
    }

    kind = file->kind;
    writable = file->writable;
    inode = file->inode;
    pipe = file->pipe;
    file->kind = MINIRV_FILE_CLOSING;
    spinlock_release(&file_table.lock);

    if (kind == MINIRV_FILE_INODE)
    {
        (void)inode_put(inode);
        /*
         * The current filesystem has no journal or shutdown syscall.  Make a
         * completed writable-file lifetime durable before close returns so a
         * normal shell command followed by a VM stop does not lose data that
         * is still only present in the write-back cache.
         */
        if (writable != 0)
        {
            (void)buffer_cache_flush();
        }
    }
    else if (kind == MINIRV_FILE_PIPE_READER)
    {
        pipe_close_reader(pipe);
    }
    else if (kind == MINIRV_FILE_PIPE_WRITER)
    {
        pipe_close_writer(pipe);
    }

    spinlock_acquire(&file_table.lock);
    file->readable = 0;
    file->writable = 0;
    file->offset = 0U;
    file->inode = 0;
    file->pipe = 0;
    file->kind = MINIRV_FILE_NONE;
    spinlock_release(&file_table.lock);
}

i32 vfs_file_from_inode(
    struct minirv_inode *inode,
    i32 readable,
    i32 writable,
    struct vfs_file **result)
{
    if (
        inode == 0 ||
        result == 0 ||
        (readable == 0 && writable == 0))
    {
        return MINIRV_EINVAL;
    }
    return file_allocate(
        MINIRV_FILE_INODE,
        readable,
        writable,
        inode,
        0,
        result);
}

i32 vfs_file_get_console(
    i32 readable,
    struct vfs_file **result)
{
    struct vfs_file *file;
    i32 status;

    if (result == 0 || file_table.initialized == 0)
    {
        return result == 0 ? MINIRV_EINVAL : MINIRV_EAGAIN;
    }
    file = readable != 0 ? console_input : console_output;
    status = vfs_file_duplicate(file);
    if (status < 0)
    {
        return status;
    }
    *result = file;
    return MINIRV_OK;
}

i32 vfs_file_create_pipe(
    struct vfs_file **reader,
    struct vfs_file **writer)
{
    struct minirv_pipe *pipe;
    struct vfs_file *read_file;
    struct vfs_file *write_file;
    i32 status;

    if (reader == 0 || writer == 0)
    {
        return MINIRV_EINVAL;
    }
    status = pipe_allocate(&pipe);
    if (status < 0)
    {
        return status;
    }
    status = file_allocate(
        MINIRV_FILE_PIPE_READER, 1, 0, 0, pipe, &read_file);
    if (status < 0)
    {
        pipe_close_reader(pipe);
        pipe_close_writer(pipe);
        return status;
    }
    status = file_allocate(
        MINIRV_FILE_PIPE_WRITER, 0, 1, 0, pipe, &write_file);
    if (status < 0)
    {
        vfs_file_close(read_file);
        pipe_close_writer(pipe);
        return status;
    }

    *reader = read_file;
    *writer = write_file;
    return MINIRV_OK;
}

isize vfs_file_read(
    struct vfs_file *file,
    void *buffer,
    usize length)
{
    isize result;
    i32 status;

    if (
        file_pointer_is_valid(file) == 0 ||
        (buffer == 0 && length != 0U))
    {
        return MINIRV_EINVAL;
    }
    if (file->readable == 0)
    {
        return MINIRV_EACCES;
    }

    sleeplock_acquire(&file->io_lock);
    if (file->kind == MINIRV_FILE_INODE)
    {
        status = inode_lock(file->inode);
        if (status < 0)
        {
            sleeplock_release(&file->io_lock);
            return status;
        }
        if (file->inode->type == MINIRV_INODE_DIRECTORY)
        {
            inode_unlock(file->inode);
            sleeplock_release(&file->io_lock);
            return MINIRV_EISDIR;
        }
        result = inode_read(file->inode, buffer, length, file->offset);
        inode_unlock(file->inode);
        if (result > 0)
        {
            file->offset += (u64)result;
        }
    }
    else if (file->kind == MINIRV_FILE_CONSOLE)
    {
        result = console_read_kernel_blocking(buffer, length);
    }
    else if (file->kind == MINIRV_FILE_PIPE_READER)
    {
        result = pipe_read(file->pipe, buffer, length);
    }
    else
    {
        result = MINIRV_EBADF;
    }
    sleeplock_release(&file->io_lock);
    return result;
}

static isize vfs_file_write_impl(
    struct vfs_file *file,
    const void *buffer,
    usize length)
{
    isize result;
    i32 status;

    if (
        file_pointer_is_valid(file) == 0 ||
        (buffer == 0 && length != 0U))
    {
        return MINIRV_EINVAL;
    }
    if (file->writable == 0)
    {
        return MINIRV_EACCES;
    }

    sleeplock_acquire(&file->io_lock);
    if (file->kind == MINIRV_FILE_INODE)
    {
        status = inode_lock(file->inode);
        if (status < 0)
        {
            sleeplock_release(&file->io_lock);
            return status;
        }
        if (file->inode->type == MINIRV_INODE_DIRECTORY)
        {
            inode_unlock(file->inode);
            sleeplock_release(&file->io_lock);
            return MINIRV_EISDIR;
        }
        result = inode_write(file->inode, buffer, length, file->offset);
        inode_unlock(file->inode);
        if (result > 0)
        {
            file->offset += (u64)result;
        }
    }
    else if (file->kind == MINIRV_FILE_CONSOLE)
    {
        result = console_write_kernel(buffer, length);
    }
    else if (file->kind == MINIRV_FILE_PIPE_WRITER)
    {
        result = pipe_write(file->pipe, buffer, length);
    }
    else
    {
        result = MINIRV_EBADF;
    }
    sleeplock_release(&file->io_lock);
    return result;
}

isize vfs_file_write(
    struct vfs_file *file,
    const void *buffer,
    usize length)
{
    isize result;
    i32 status;

    if (
        file_pointer_is_valid(file) == 0 ||
        file->kind != MINIRV_FILE_INODE)
    {
        return vfs_file_write_impl(file, buffer, length);
    }

    status = journal_begin();
    if (status < 0)
    {
        return status;
    }
    result = vfs_file_write_impl(file, buffer, length);
    if (result < 0)
    {
        status = journal_abort();
        return status < 0 ? status : result;
    }
    status = journal_commit();
    return status < 0 ? status : result;
}

i32 vfs_file_stat(
    struct vfs_file *file,
    struct minirv_file_stat *status_buffer)
{
    i32 status;

    if (
        file_pointer_is_valid(file) == 0 ||
        status_buffer == 0)
    {
        return MINIRV_EINVAL;
    }

    file_zero(status_buffer, sizeof(*status_buffer));
    sleeplock_acquire(&file->io_lock);
    if (file->kind == MINIRV_FILE_INODE)
    {
        status = inode_lock(file->inode);
        if (status < 0)
        {
            sleeplock_release(&file->io_lock);
            return status;
        }
        status_buffer->type = file->inode->type;
        status_buffer->inode_number = file->inode->number;
        status_buffer->size = file->inode->size;
        status_buffer->link_count = file->inode->link_count;
        status_buffer->major = file->inode->major;
        status_buffer->minor = file->inode->minor;
        inode_unlock(file->inode);
    }
    else if (file->kind == MINIRV_FILE_CONSOLE)
    {
        status_buffer->type = MINIRV_USER_FILE_CONSOLE;
    }
    else if (
        file->kind == MINIRV_FILE_PIPE_READER ||
        file->kind == MINIRV_FILE_PIPE_WRITER)
    {
        status_buffer->type = MINIRV_USER_FILE_PIPE;
    }
    else
    {
        sleeplock_release(&file->io_lock);
        return MINIRV_EBADF;
    }
    sleeplock_release(&file->io_lock);
    return MINIRV_OK;
}

isize vfs_read_at(
    struct vfs_file *file,
    void *kernel_buffer,
    usize length,
    u64 offset)
{
    isize result;
    i32 status;

    if (
        file_pointer_is_valid(file) == 0 ||
        (kernel_buffer == 0 && length != 0U))
    {
        return MINIRV_EINVAL;
    }
    if (
        file->kind != MINIRV_FILE_INODE ||
        file->readable == 0)
    {
        return MINIRV_EACCES;
    }

    sleeplock_acquire(&file->io_lock);
    status = inode_lock(file->inode);
    if (status < 0)
    {
        sleeplock_release(&file->io_lock);
        return status;
    }
    if (file->inode->type != MINIRV_INODE_FILE)
    {
        inode_unlock(file->inode);
        sleeplock_release(&file->io_lock);
        return MINIRV_EISDIR;
    }
    result = inode_read(file->inode, kernel_buffer, length, offset);
    inode_unlock(file->inode);
    sleeplock_release(&file->io_lock);
    return result;
}

void vfs_close_kernel(struct vfs_file *file)
{
    vfs_file_close(file);
}
