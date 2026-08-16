#include "../../include/api/core/sync.h"
#include "../../include/api/io/filesystem.h"
#include "../../include/base/constants.h"
#include "../../include/base/error.h"
#include "../../include/base/types.h"
#include "../../../user/include/file.h"
#include "../buffer_cache/buffer_cache_internal.h"
#include "../fs_journal/journal_internal.h"
#include "directory_internal.h"
#include "file_internal.h"
#include "fs_format.h"
#include "inode_internal.h"
#include "namespace_internal.h"
#include "path_internal.h"

static struct sleeplock namespace_lock;
static i32 namespace_initialized;

static i32 namespace_name_is_special(
    const char *name,
    usize length)
{
    return
        (length == 1U && name[0] == '.') ||
        (length == 2U && name[0] == '.' && name[1] == '.');
}

static i32 namespace_inode_type(
    struct minirv_inode *inode,
    u16 *type)
{
    i32 status;

    status = inode_lock(inode);
    if (status < 0)
    {
        return status;
    }
    *type = inode->type;
    inode_unlock(inode);
    return MINIRV_OK;
}

static u32 namespace_user_file_type(u16 type)
{
    switch (type)
    {
        case MINIRV_INODE_DIRECTORY:
            return MINIRV_USER_FILE_DIRECTORY;
        case MINIRV_INODE_FILE:
            return MINIRV_USER_FILE_REGULAR;
        case MINIRV_INODE_DEVICE:
            return MINIRV_USER_FILE_DEVICE;
        default:
            return MINIRV_USER_FILE_UNKNOWN;
    }
}

static void namespace_zero(void *destination, usize length)
{
    u8 *bytes;
    usize index;

    bytes = (u8 *)destination;
    for (index = 0U; index < length; index++)
    {
        bytes[index] = 0U;
    }
}

static i32 namespace_set_link_count(
    struct minirv_inode *inode,
    u16 expected,
    u16 replacement)
{
    i32 status;

    status = inode_lock(inode);
    if (status < 0)
    {
        return status;
    }
    if (inode->link_count != expected)
    {
        inode_unlock(inode);
        return MINIRV_EBUSY;
    }
    inode->link_count = replacement;
    inode->metadata_dirty = 1;
    status = inode_sync(inode);
    if (status < 0)
    {
        inode->link_count = expected;
        inode->metadata_dirty = 1;
        (void)inode_sync(inode);
    }
    inode_unlock(inode);
    return status;
}

static i32 namespace_adjust_parent_links(
    struct minirv_inode *parent,
    i32 increment)
{
    u16 previous;
    u16 replacement;
    i32 status;

    status = inode_lock(parent);
    if (status < 0)
    {
        return status;
    }
    if (parent->type != MINIRV_INODE_DIRECTORY)
    {
        inode_unlock(parent);
        return MINIRV_ENOTDIR;
    }
    previous = parent->link_count;
    if (
        (increment > 0 && previous == 0xffffU) ||
        (increment < 0 && previous == 0U))
    {
        inode_unlock(parent);
        return MINIRV_ENOSPC;
    }
    replacement = increment > 0
        ? (u16)(previous + 1U)
        : (u16)(previous - 1U);
    parent->link_count = replacement;
    parent->metadata_dirty = 1;
    status = inode_sync(parent);
    if (status < 0)
    {
        parent->link_count = previous;
        parent->metadata_dirty = 1;
        (void)inode_sync(parent);
    }
    inode_unlock(parent);
    return status;
}

static void namespace_discard_inode(struct minirv_inode *inode)
{
    if (inode_lock(inode) < 0)
    {
        (void)inode_put(inode);
        return;
    }
    inode->link_count = 0U;
    inode->metadata_dirty = 1;
    if (inode_sync(inode) == MINIRV_OK)
    {
        (void)inode_free(inode);
    }
    inode_unlock(inode);
    (void)inode_put(inode);
}

i32 namespace_system_init(void)
{
    if (namespace_initialized != 0)
    {
        return MINIRV_OK;
    }
    sleeplock_init(&namespace_lock, "fs-namespace");
    namespace_initialized = 1;
    return MINIRV_OK;
}

i32 namespace_open(
    struct minirv_inode *cwd,
    const char *path,
    usize path_length,
    i32 flags,
    struct vfs_file **result)
{
    struct minirv_inode *inode;
    u16 type;
    i32 status;

    if (
        result == 0 ||
        flags == 0 ||
        (flags & ~MINIRV_OPEN_VALID_MASK) != 0)
    {
        return MINIRV_EINVAL;
    }
    if (namespace_initialized == 0)
    {
        return MINIRV_EAGAIN;
    }

    sleeplock_acquire(&namespace_lock);
    status = path_resolve(cwd, path, path_length, &inode);
    if (status < 0)
    {
        sleeplock_release(&namespace_lock);
        return status;
    }
    status = namespace_inode_type(inode, &type);
    if (status < 0)
    {
        (void)inode_put(inode);
        sleeplock_release(&namespace_lock);
        return status;
    }
    if (type == MINIRV_INODE_DIRECTORY)
    {
        (void)inode_put(inode);
        sleeplock_release(&namespace_lock);
        return MINIRV_EISDIR;
    }
    if (type != MINIRV_INODE_FILE)
    {
        (void)inode_put(inode);
        sleeplock_release(&namespace_lock);
        return MINIRV_ENOSYS;
    }

    status = vfs_file_from_inode(
        inode,
        flags & MINIRV_OPEN_READ,
        flags & MINIRV_OPEN_WRITE,
        result);
    if (status < 0)
    {
        (void)inode_put(inode);
    }
    sleeplock_release(&namespace_lock);
    return status;
}

static i32 namespace_create_impl(
    struct minirv_inode *cwd,
    const char *path,
    usize path_length,
    struct vfs_file **result)
{
    struct minirv_inode *parent;
    struct minirv_inode *inode;
    struct minirv_inode *removed;
    char name[MINIRV_FS_NAME_MAX];
    usize name_length;
    i32 trailing_slash;
    i32 created;
    i32 status;
    u16 type;

    if (result == 0 || namespace_initialized == 0)
    {
        return result == 0 ? MINIRV_EINVAL : MINIRV_EAGAIN;
    }

    sleeplock_acquire(&namespace_lock);
    status = path_resolve_parent(
        cwd, path, path_length, &parent,
        name, &name_length, &trailing_slash);
    if (status < 0)
    {
        sleeplock_release(&namespace_lock);
        return status;
    }
    if (
        trailing_slash != 0 ||
        namespace_name_is_special(name, name_length) != 0)
    {
        (void)inode_put(parent);
        sleeplock_release(&namespace_lock);
        return trailing_slash != 0 ? MINIRV_ENOTDIR : MINIRV_EINVAL;
    }

    created = 0;
    status = directory_lookup(parent, name, name_length, &inode);
    if (status == MINIRV_ENOENT)
    {
        status = inode_allocate(MINIRV_INODE_FILE, &inode);
        if (status < 0)
        {
            (void)inode_put(parent);
            sleeplock_release(&namespace_lock);
            return status;
        }
        status = namespace_set_link_count(inode, 0U, 1U);
        if (status < 0)
        {
            namespace_discard_inode(inode);
            (void)inode_put(parent);
            sleeplock_release(&namespace_lock);
            return status;
        }
        status = directory_insert(parent, name, name_length, inode);
        if (status < 0)
        {
            namespace_discard_inode(inode);
            (void)inode_put(parent);
            sleeplock_release(&namespace_lock);
            return status;
        }
        created = 1;
    }
    else if (status < 0)
    {
        (void)inode_put(parent);
        sleeplock_release(&namespace_lock);
        return status;
    }
    else
    {
        status = namespace_inode_type(inode, &type);
        if (status < 0 || type != MINIRV_INODE_FILE)
        {
            (void)inode_put(inode);
            (void)inode_put(parent);
            sleeplock_release(&namespace_lock);
            return status < 0 ? status : MINIRV_EISDIR;
        }
        status = inode_lock(inode);
        if (status == MINIRV_OK)
        {
            status = inode_truncate(inode);
            inode_unlock(inode);
        }
        if (status < 0)
        {
            (void)inode_put(inode);
            (void)inode_put(parent);
            sleeplock_release(&namespace_lock);
            return status;
        }
    }

    status = vfs_file_from_inode(inode, 1, 1, result);
    if (status < 0)
    {
        if (created != 0 &&
            directory_remove(parent, name, name_length, &removed) ==
                MINIRV_OK)
        {
            (void)inode_put(inode);
            namespace_discard_inode(removed);
        }
        else
        {
            (void)inode_put(inode);
        }
    }
    (void)inode_put(parent);
    sleeplock_release(&namespace_lock);
    return status;
}

static i32 namespace_mkdir_impl(
    struct minirv_inode *cwd,
    const char *path,
    usize path_length)
{
    struct minirv_inode *parent;
    struct minirv_inode *directory;
    struct minirv_inode *existing;
    struct minirv_inode *removed;
    char name[MINIRV_FS_NAME_MAX];
    usize name_length;
    i32 trailing_slash;
    i32 status;

    if (namespace_initialized == 0)
    {
        return MINIRV_EAGAIN;
    }
    sleeplock_acquire(&namespace_lock);
    directory = 0;
    status = path_resolve_parent(
        cwd, path, path_length, &parent,
        name, &name_length, &trailing_slash);
    if (status < 0)
    {
        sleeplock_release(&namespace_lock);
        return status;
    }
    if (namespace_name_is_special(name, name_length) != 0)
    {
        (void)inode_put(parent);
        sleeplock_release(&namespace_lock);
        return MINIRV_EINVAL;
    }
    status = directory_lookup(parent, name, name_length, &existing);
    if (status == MINIRV_OK)
    {
        (void)inode_put(existing);
        (void)inode_put(parent);
        sleeplock_release(&namespace_lock);
        return MINIRV_EEXIST;
    }
    if (status != MINIRV_ENOENT)
    {
        (void)inode_put(parent);
        sleeplock_release(&namespace_lock);
        return status;
    }

    status = inode_allocate(MINIRV_INODE_DIRECTORY, &directory);
    if (status == MINIRV_OK)
    {
        status = directory_initialize(directory, parent);
    }
    if (status == MINIRV_OK)
    {
        status = namespace_set_link_count(directory, 0U, 2U);
    }
    if (status == MINIRV_OK)
    {
        status = directory_insert(parent, name, name_length, directory);
    }
    if (status == MINIRV_OK)
    {
        status = namespace_adjust_parent_links(parent, 1);
    }
    if (status < 0)
    {
        if (directory != 0)
        {
            if (directory_remove(parent, name, name_length, &removed) ==
                MINIRV_OK)
            {
                (void)inode_put(removed);
            }
            namespace_discard_inode(directory);
        }
        (void)inode_put(parent);
        sleeplock_release(&namespace_lock);
        return status;
    }

    (void)inode_put(directory);
    (void)inode_put(parent);
    sleeplock_release(&namespace_lock);
    (void)trailing_slash;
    return MINIRV_OK;
}

static i32 namespace_unlink_impl(
    struct minirv_inode *cwd,
    const char *path,
    usize path_length)
{
    struct minirv_inode *parent;
    struct minirv_inode *target;
    struct minirv_inode *removed;
    char name[MINIRV_FS_NAME_MAX];
    usize name_length;
    i32 trailing_slash;
    i32 empty;
    i32 status;
    u16 type;
    u16 links;

    if (namespace_initialized == 0)
    {
        return MINIRV_EAGAIN;
    }
    sleeplock_acquire(&namespace_lock);
    status = path_resolve_parent(
        cwd, path, path_length, &parent,
        name, &name_length, &trailing_slash);
    if (status < 0)
    {
        sleeplock_release(&namespace_lock);
        return status;
    }
    if (namespace_name_is_special(name, name_length) != 0)
    {
        (void)inode_put(parent);
        sleeplock_release(&namespace_lock);
        return MINIRV_EINVAL;
    }
    status = directory_lookup(parent, name, name_length, &target);
    if (status < 0)
    {
        (void)inode_put(parent);
        sleeplock_release(&namespace_lock);
        return status;
    }
    if (target->number == MINIRV_FS_ROOT_INODE)
    {
        (void)inode_put(target);
        (void)inode_put(parent);
        sleeplock_release(&namespace_lock);
        return MINIRV_EBUSY;
    }
    status = inode_lock(target);
    if (status < 0)
    {
        (void)inode_put(target);
        (void)inode_put(parent);
        sleeplock_release(&namespace_lock);
        return status;
    }
    type = target->type;
    links = target->link_count;
    inode_unlock(target);
    if (trailing_slash != 0 && type != MINIRV_INODE_DIRECTORY)
    {
        (void)inode_put(target);
        (void)inode_put(parent);
        sleeplock_release(&namespace_lock);
        return MINIRV_ENOTDIR;
    }
    if (type == MINIRV_INODE_DIRECTORY)
    {
        status = directory_is_empty(target, &empty);
        if (status < 0 || empty == 0)
        {
            (void)inode_put(target);
            (void)inode_put(parent);
            sleeplock_release(&namespace_lock);
            return status < 0 ? status : MINIRV_ENOTEMPTY;
        }
    }
    status = inode_reference_count_is(target, 1U);
    if (status != 1)
    {
        (void)inode_put(target);
        (void)inode_put(parent);
        sleeplock_release(&namespace_lock);
        return status < 0 ? status : MINIRV_EBUSY;
    }

    status = directory_remove(parent, name, name_length, &removed);
    (void)inode_put(target);
    if (status < 0)
    {
        (void)inode_put(parent);
        sleeplock_release(&namespace_lock);
        return status;
    }

    if (type == MINIRV_INODE_DIRECTORY)
    {
        status = namespace_adjust_parent_links(parent, -1);
    }
    if (status == MINIRV_OK)
    {
        status = namespace_set_link_count(removed, links, 0U);
    }
    if (status == MINIRV_OK)
    {
        status = inode_lock(removed);
        if (status == MINIRV_OK)
        {
            status = inode_free(removed);
            inode_unlock(removed);
        }
    }
    if (status < 0)
    {
        (void)namespace_set_link_count(removed, 0U, links);
        if (type == MINIRV_INODE_DIRECTORY)
        {
            (void)namespace_adjust_parent_links(parent, 1);
        }
        (void)directory_insert(parent, name, name_length, removed);
    }

    (void)inode_put(removed);
    (void)inode_put(parent);
    sleeplock_release(&namespace_lock);
    return status;
}

static i32 namespace_finish_transaction(i32 status)
{
    i32 journal_status;

    if (status < 0)
    {
        journal_status = journal_abort();
        return journal_status < 0 ? journal_status : status;
    }
    return journal_commit();
}

i32 namespace_create(
    struct minirv_inode *cwd,
    const char *path,
    usize path_length,
    struct vfs_file **result)
{
    i32 status;
    i32 journal_status;

    status = journal_begin();
    if (status < 0)
    {
        return status;
    }
    status = namespace_create_impl(cwd, path, path_length, result);
    if (status < 0)
    {
        return namespace_finish_transaction(status);
    }
    journal_status = journal_commit();
    if (journal_status < 0 && result != 0 && *result != 0)
    {
        vfs_file_close(*result);
        *result = 0;
    }
    return journal_status;
}

i32 namespace_mkdir(
    struct minirv_inode *cwd,
    const char *path,
    usize path_length)
{
    i32 status;

    status = journal_begin();
    if (status < 0)
    {
        return status;
    }
    status = namespace_mkdir_impl(cwd, path, path_length);
    return namespace_finish_transaction(status);
}

i32 namespace_unlink(
    struct minirv_inode *cwd,
    const char *path,
    usize path_length)
{
    i32 status;

    status = journal_begin();
    if (status < 0)
    {
        return status;
    }
    status = namespace_unlink_impl(cwd, path, path_length);
    return namespace_finish_transaction(status);
}

i32 namespace_resolve_directory(
    struct minirv_inode *cwd,
    const char *path,
    usize path_length,
    struct minirv_inode **result)
{
    struct minirv_inode *inode;
    u16 type;
    i32 status;

    if (result == 0 || namespace_initialized == 0)
    {
        return result == 0 ? MINIRV_EINVAL : MINIRV_EAGAIN;
    }
    inode = 0;
    sleeplock_acquire(&namespace_lock);
    status = path_resolve(cwd, path, path_length, &inode);
    if (status == MINIRV_OK)
    {
        status = namespace_inode_type(inode, &type);
    }
    if (status == MINIRV_OK && type != MINIRV_INODE_DIRECTORY)
    {
        status = MINIRV_ENOTDIR;
    }
    if (status < 0 && inode != 0)
    {
        (void)inode_put(inode);
    }
    sleeplock_release(&namespace_lock);
    if (status == MINIRV_OK)
    {
        *result = inode;
    }
    return status;
}

i32 namespace_readdir(
    struct minirv_inode *cwd,
    const char *path,
    usize path_length,
    u32 visible_index,
    struct minirv_directory_entry *result)
{
    struct directory_entry_info info;
    struct minirv_inode *directory;
    struct minirv_inode *target;
    usize index;
    u16 type;
    i32 status;

    if (result == 0 || namespace_initialized == 0)
    {
        return result == 0 ? MINIRV_EINVAL : MINIRV_EAGAIN;
    }

    sleeplock_acquire(&namespace_lock);
    status = path_resolve(cwd, path, path_length, &directory);
    if (status < 0)
    {
        sleeplock_release(&namespace_lock);
        return status;
    }
    status = directory_enumerate(directory, visible_index, &info);
    (void)inode_put(directory);
    if (status <= 0)
    {
        sleeplock_release(&namespace_lock);
        return status;
    }

    status = inode_get(info.inode_number, &target);
    if (status == MINIRV_OK)
    {
        status = namespace_inode_type(target, &type);
        (void)inode_put(target);
    }
    if (status < 0)
    {
        sleeplock_release(&namespace_lock);
        return status;
    }
    if (info.name_length >= MINIRV_DIRECTORY_ENTRY_NAME_CAPACITY)
    {
        sleeplock_release(&namespace_lock);
        return MINIRV_ENAMETOOLONG;
    }

    namespace_zero(result, sizeof(*result));
    result->type = namespace_user_file_type(type);
    result->name_length = (u32)info.name_length;
    for (index = 0U; index < info.name_length; index++)
    {
        result->name[index] = info.name[index];
    }
    sleeplock_release(&namespace_lock);
    return 1;
}

i32 vfs_open_kernel(
    const char *path,
    struct vfs_file **result)
{
    usize length;

    if (path == 0 || result == 0 || path[0] != '/')
    {
        return MINIRV_EINVAL;
    }
    length = 0U;
    while (
        length < MINIRV_MAX_PATH_LENGTH &&
        path[length] != '\0')
    {
        length++;
    }
    if (length == 0U || length >= MINIRV_MAX_PATH_LENGTH)
    {
        return length >= MINIRV_MAX_PATH_LENGTH
            ? MINIRV_ENAMETOOLONG
            : MINIRV_EINVAL;
    }
    return namespace_open(
        0,
        path,
        length,
        MINIRV_OPEN_READ,
        result);
}
