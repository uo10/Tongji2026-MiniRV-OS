#include "../../include/api/core/process.h"
#include "../../include/api/core/syscall.h"
#include "../../include/api/core/usercopy.h"
#include "../../include/api/io/file_syscalls.h"
#include "../../include/api/io/process_io.h"
#include "../../include/base/constants.h"
#include "../../include/base/error.h"
#include "../../include/base/types.h"
#include "../../../user/include/file.h"
#include "../../../user/include/syscall_ids.h"
#include "../filesystem/file_internal.h"
#include "../filesystem/inode_internal.h"
#include "../filesystem/namespace_internal.h"
#include "../process_io/process_io_internal.h"

#define FILE_SYSCALL_IO_CHUNK 256U

static i32 file_syscall_current(
    struct process_io **io,
    struct address_space **space)
{
    *io = process_current_io();
    *space = process_current_address_space();
    if (*io == 0)
    {
        return MINIRV_EAGAIN;
    }
    if (*space == 0)
    {
        return MINIRV_EFAULT;
    }
    return MINIRV_OK;
}

static i32 file_syscall_path(char path[MINIRV_MAX_PATH_LENGTH],
                             usize *length)
{
    struct address_space *space;
    vaddr_t user_path;
    usize index;
    i32 status;

    status = syscall_get_address(0, &user_path);
    if (status < 0)
    {
        return status;
    }
    space = process_current_address_space();
    if (space == 0)
    {
        return MINIRV_EFAULT;
    }
    for (index = 0U; index < MINIRV_MAX_PATH_LENGTH; index++)
    {
        if (user_path + index < user_path)
        {
            return MINIRV_EFAULT;
        }
        status = copy_from_user(
            space, &path[index], user_path + index, 1U);
        if (status < 0)
        {
            return status;
        }
        if (path[index] == '\0')
        {
            if (index == 0U)
            {
                return MINIRV_EINVAL;
            }
            *length = index;
            return MINIRV_OK;
        }
    }
    return MINIRV_ENAMETOOLONG;
}

static i32 file_syscall_transfer_arguments(
    file_descriptor_t *descriptor,
    vaddr_t *address,
    usize *length)
{
    i32 signed_length;
    i32 status;

    status = syscall_get_i32(0, descriptor);
    if (status < 0)
    {
        return status;
    }
    status = syscall_get_address(1, address);
    if (status < 0)
    {
        return status;
    }
    status = syscall_get_i32(2, &signed_length);
    if (status < 0)
    {
        return status;
    }
    if (signed_length < 0)
    {
        return MINIRV_EINVAL;
    }
    *length = (usize)signed_length;
    if ((vaddr_t)(*address + (vaddr_t)*length) < *address)
    {
        return MINIRV_EFAULT;
    }
    return MINIRV_OK;
}

static i64 file_syscall_read(void)
{
    u8 buffer[FILE_SYSCALL_IO_CHUNK];
    struct address_space *space;
    struct process_io *io;
    struct vfs_file *file;
    file_descriptor_t descriptor;
    vaddr_t destination;
    usize requested;
    usize completed;
    usize chunk;
    isize transferred;
    i32 status;

    status = file_syscall_transfer_arguments(
        &descriptor, &destination, &requested);
    if (status < 0)
    {
        return status;
    }
    status = file_syscall_current(&io, &space);
    if (status < 0)
    {
        return status;
    }
    file = process_io_acquire_file(io, descriptor);
    if (file == 0)
    {
        return MINIRV_EBADF;
    }

    completed = 0U;
    while (completed < requested)
    {
        chunk = requested - completed;
        if (chunk > sizeof(buffer))
        {
            chunk = sizeof(buffer);
        }
        transferred = vfs_file_read(file, buffer, chunk);
        if (transferred <= 0)
        {
            vfs_file_close(file);
            return completed != 0U ? (i64)completed : (i64)transferred;
        }
        status = copy_to_user(
            space, destination + completed, buffer, (usize)transferred);
        if (status < 0)
        {
            vfs_file_close(file);
            return completed != 0U ? (i64)completed : status;
        }
        completed += (usize)transferred;
        if ((usize)transferred < chunk)
        {
            break;
        }
    }
    vfs_file_close(file);
    return (i64)completed;
}

static i64 file_syscall_write(void)
{
    u8 buffer[FILE_SYSCALL_IO_CHUNK];
    struct address_space *space;
    struct process_io *io;
    struct vfs_file *file;
    file_descriptor_t descriptor;
    vaddr_t source;
    usize requested;
    usize completed;
    usize chunk;
    isize transferred;
    i32 status;

    status = file_syscall_transfer_arguments(
        &descriptor, &source, &requested);
    if (status < 0)
    {
        return status;
    }
    status = file_syscall_current(&io, &space);
    if (status < 0)
    {
        return status;
    }
    file = process_io_acquire_file(io, descriptor);
    if (file == 0)
    {
        return MINIRV_EBADF;
    }

    completed = 0U;
    while (completed < requested)
    {
        chunk = requested - completed;
        if (chunk > sizeof(buffer))
        {
            chunk = sizeof(buffer);
        }
        status = copy_from_user(space, buffer, source + completed, chunk);
        if (status < 0)
        {
            vfs_file_close(file);
            return completed != 0U ? (i64)completed : status;
        }
        transferred = vfs_file_write(file, buffer, chunk);
        if (transferred <= 0)
        {
            vfs_file_close(file);
            return completed != 0U ? (i64)completed : (i64)transferred;
        }
        completed += (usize)transferred;
        if ((usize)transferred < chunk)
        {
            break;
        }
    }
    vfs_file_close(file);
    return (i64)completed;
}

static i64 file_syscall_open(void)
{
    char path[MINIRV_MAX_PATH_LENGTH];
    struct process_io *io;
    struct address_space *space;
    struct minirv_inode *cwd;
    struct vfs_file *file;
    file_descriptor_t descriptor;
    usize path_length;
    i32 flags;
    i32 status;

    status = file_syscall_path(path, &path_length);
    if (status < 0)
    {
        return status;
    }
    status = syscall_get_i32(1, &flags);
    if (status < 0)
    {
        return status;
    }
    status = file_syscall_current(&io, &space);
    if (status < 0)
    {
        return status;
    }
    (void)space;
    status = process_io_acquire_cwd(io, &cwd);
    if (status < 0)
    {
        return status;
    }
    status = namespace_open(cwd, path, path_length, flags, &file);
    (void)inode_put(cwd);
    if (status < 0)
    {
        return status;
    }
    descriptor = process_io_install_file(io, file);
    if (descriptor < 0)
    {
        vfs_file_close(file);
    }
    return descriptor;
}

static i64 file_syscall_close(void)
{
    struct process_io *io;
    struct address_space *space;
    file_descriptor_t descriptor;
    i32 status;

    status = syscall_get_i32(0, &descriptor);
    if (status < 0)
    {
        return status;
    }
    status = file_syscall_current(&io, &space);
    if (status < 0)
    {
        return status;
    }
    (void)space;
    return process_io_close_file(io, descriptor);
}

static i64 file_syscall_create(void)
{
    char path[MINIRV_MAX_PATH_LENGTH];
    struct process_io *io;
    struct address_space *space;
    struct minirv_inode *cwd;
    struct vfs_file *file;
    file_descriptor_t descriptor;
    usize path_length;
    i32 status;

    status = file_syscall_path(path, &path_length);
    if (status < 0)
    {
        return status;
    }
    status = file_syscall_current(&io, &space);
    if (status < 0)
    {
        return status;
    }
    (void)space;
    status = process_io_acquire_cwd(io, &cwd);
    if (status < 0)
    {
        return status;
    }
    status = namespace_create(cwd, path, path_length, &file);
    (void)inode_put(cwd);
    if (status < 0)
    {
        return status;
    }
    descriptor = process_io_install_file(io, file);
    if (descriptor < 0)
    {
        vfs_file_close(file);
    }
    return descriptor;
}

static i64 file_syscall_unlink(void)
{
    char path[MINIRV_MAX_PATH_LENGTH];
    struct process_io *io;
    struct address_space *space;
    struct minirv_inode *cwd;
    usize path_length;
    i32 status;

    status = file_syscall_path(path, &path_length);
    if (status < 0)
    {
        return status;
    }
    status = file_syscall_current(&io, &space);
    if (status < 0)
    {
        return status;
    }
    (void)space;
    status = process_io_acquire_cwd(io, &cwd);
    if (status < 0)
    {
        return status;
    }
    status = namespace_unlink(cwd, path, path_length);
    (void)inode_put(cwd);
    return status;
}

static i64 file_syscall_mkdir(void)
{
    char path[MINIRV_MAX_PATH_LENGTH];
    struct process_io *io;
    struct address_space *space;
    struct minirv_inode *cwd;
    usize path_length;
    i32 status;

    status = file_syscall_path(path, &path_length);
    if (status < 0)
    {
        return status;
    }
    status = file_syscall_current(&io, &space);
    if (status < 0)
    {
        return status;
    }
    (void)space;
    status = process_io_acquire_cwd(io, &cwd);
    if (status < 0)
    {
        return status;
    }
    status = namespace_mkdir(cwd, path, path_length);
    (void)inode_put(cwd);
    return status;
}

static i64 file_syscall_chdir(void)
{
    char path[MINIRV_MAX_PATH_LENGTH];
    struct process_io *io;
    struct address_space *space;
    struct minirv_inode *cwd;
    struct minirv_inode *new_cwd;
    usize path_length;
    i32 status;

    status = file_syscall_path(path, &path_length);
    if (status < 0)
    {
        return status;
    }
    status = file_syscall_current(&io, &space);
    if (status < 0)
    {
        return status;
    }
    (void)space;
    status = process_io_acquire_cwd(io, &cwd);
    if (status < 0)
    {
        return status;
    }
    status = namespace_resolve_directory(
        cwd, path, path_length, &new_cwd);
    (void)inode_put(cwd);
    if (status < 0)
    {
        return status;
    }
    status = process_io_replace_cwd(io, new_cwd);
    if (status < 0)
    {
        (void)inode_put(new_cwd);
    }
    return status;
}

static i64 file_syscall_dup(void)
{
    struct process_io *io;
    struct address_space *space;
    file_descriptor_t descriptor;
    i32 status;

    status = syscall_get_i32(0, &descriptor);
    if (status < 0)
    {
        return status;
    }
    status = file_syscall_current(&io, &space);
    if (status < 0)
    {
        return status;
    }
    (void)space;
    return process_io_duplicate_file(io, descriptor);
}

static i64 file_syscall_pipe(void)
{
    struct process_io *io;
    struct address_space *space;
    struct vfs_file *reader;
    struct vfs_file *writer;
    file_descriptor_t descriptors[2];
    vaddr_t user_descriptors;
    i32 status;

    status = syscall_get_address(0, &user_descriptors);
    if (status < 0)
    {
        return status;
    }
    status = file_syscall_current(&io, &space);
    if (status < 0)
    {
        return status;
    }
    status = vfs_file_create_pipe(&reader, &writer);
    if (status < 0)
    {
        return status;
    }
    status = process_io_install_pair(
        io, reader, writer, descriptors);
    if (status < 0)
    {
        vfs_file_close(writer);
        vfs_file_close(reader);
        return status;
    }
    status = copy_to_user(
        space, user_descriptors, descriptors, sizeof(descriptors));
    if (status < 0)
    {
        (void)process_io_close_file(io, descriptors[1]);
        (void)process_io_close_file(io, descriptors[0]);
        return status;
    }
    return MINIRV_OK;
}

static i64 file_syscall_fstat(void)
{
    struct minirv_file_stat file_status;
    struct process_io *io;
    struct address_space *space;
    struct vfs_file *file;
    file_descriptor_t descriptor;
    vaddr_t user_status;
    i32 status;

    status = syscall_get_i32(0, &descriptor);
    if (status < 0)
    {
        return status;
    }
    status = syscall_get_address(1, &user_status);
    if (status < 0)
    {
        return status;
    }
    status = file_syscall_current(&io, &space);
    if (status < 0)
    {
        return status;
    }
    file = process_io_acquire_file(io, descriptor);
    if (file == 0)
    {
        return MINIRV_EBADF;
    }
    status = vfs_file_stat(file, &file_status);
    vfs_file_close(file);
    if (status < 0)
    {
        return status;
    }
    return copy_to_user(
        space, user_status, &file_status, sizeof(file_status));
}

static i64 file_syscall_readdir(void)
{
    char path[MINIRV_MAX_PATH_LENGTH];
    struct minirv_directory_entry entry;
    struct process_io *io;
    struct address_space *space;
    struct minirv_inode *cwd;
    vaddr_t user_entry;
    usize path_length;
    i32 signed_index;
    i32 status;

    status = file_syscall_path(path, &path_length);
    if (status < 0)
    {
        return status;
    }
    status = syscall_get_i32(1, &signed_index);
    if (status < 0)
    {
        return status;
    }
    if (signed_index < 0)
    {
        return MINIRV_EINVAL;
    }
    status = syscall_get_address(2, &user_entry);
    if (status < 0)
    {
        return status;
    }
    status = file_syscall_current(&io, &space);
    if (status < 0)
    {
        return status;
    }
    status = process_io_acquire_cwd(io, &cwd);
    if (status < 0)
    {
        return status;
    }
    status = namespace_readdir(
        cwd, path, path_length, (u32)signed_index, &entry);
    (void)inode_put(cwd);
    if (status <= 0)
    {
        return status;
    }
    status = copy_to_user(space, user_entry, &entry, sizeof(entry));
    return status < 0 ? status : 1;
}

struct file_syscall_registration
{
    u32 identifier;
    syscall_handler_t handler;
};

i32 file_syscalls_register(void)
{
    static const struct file_syscall_registration registrations[] = {
        {MINIRV_SYS_READ, file_syscall_read},
        {MINIRV_SYS_WRITE, file_syscall_write},
        {MINIRV_SYS_OPEN, file_syscall_open},
        {MINIRV_SYS_CLOSE, file_syscall_close},
        {MINIRV_SYS_CREATE, file_syscall_create},
        {MINIRV_SYS_UNLINK, file_syscall_unlink},
        {MINIRV_SYS_MKDIR, file_syscall_mkdir},
        {MINIRV_SYS_CHDIR, file_syscall_chdir},
        {MINIRV_SYS_DUP, file_syscall_dup},
        {MINIRV_SYS_PIPE, file_syscall_pipe},
        {MINIRV_SYS_FSTAT, file_syscall_fstat},
        {MINIRV_SYS_READDIR, file_syscall_readdir}
    };
    usize index;
    i32 status;

    status = vfs_file_system_init();
    if (status < 0)
    {
        return status;
    }
    for (
        index = 0U;
        index < sizeof(registrations) / sizeof(registrations[0]);
        index++)
    {
        status = syscall_register(
            registrations[index].identifier,
            registrations[index].handler);
        if (status < 0)
        {
            return status;
        }
    }
    return MINIRV_OK;
}
