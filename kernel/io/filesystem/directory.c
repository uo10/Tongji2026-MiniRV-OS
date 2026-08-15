#include "../../include/base/error.h"
#include "../../include/base/types.h"
#include "directory_internal.h"
#include "fs_format.h"
#include "inode_internal.h"
#include "superblock_internal.h"

static void directory_zero(void *destination, usize length)
{
    u8 *bytes;
    usize index;

    bytes = (u8 *)destination;
    for (index = 0U; index < length; index++)
    {
        bytes[index] = 0U;
    }
}

static i32 directory_name_is_special(
    const char *name,
    usize name_length)
{
    if (
        name_length == 1U &&
        name[0] == '.')
    {
        return 1;
    }
    if (
        name_length == 2U &&
        name[0] == '.' &&
        name[1] == '.')
    {
        return 1;
    }
    return 0;
}

static i32 directory_name_validate(
    const char *name,
    usize name_length)
{
    usize index;

    if (
        name == 0 ||
        name_length == 0U ||
        name_length > MINIRV_FS_NAME_MAX)
    {
        return MINIRV_EINVAL;
    }

    for (index = 0U; index < name_length; index++)
    {
        if (name[index] == '\0' || name[index] == '/')
        {
            return MINIRV_EINVAL;
        }
    }

    return MINIRV_OK;
}

static i32 directory_disk_name_validate(
    const char name[MINIRV_FS_NAME_MAX])
{
    usize index;
    i32 terminated;

    if (name[0] == '\0')
    {
        return MINIRV_EINVAL;
    }

    terminated = 0;
    for (index = 0U; index < MINIRV_FS_NAME_MAX; index++)
    {
        if (name[index] == '/')
        {
            return MINIRV_EINVAL;
        }
        if (name[index] == '\0')
        {
            terminated = 1;
        }
        else if (terminated != 0)
        {
            return MINIRV_EINVAL;
        }
    }

    return MINIRV_OK;
}

static i32 directory_name_matches(
    const char disk_name[MINIRV_FS_NAME_MAX],
    const char *name,
    usize name_length)
{
    usize index;

    for (index = 0U; index < name_length; index++)
    {
        if (disk_name[index] != name[index])
        {
            return 0;
        }
    }

    for (index = name_length; index < MINIRV_FS_NAME_MAX; index++)
    {
        if (disk_name[index] != '\0')
        {
            return 0;
        }
    }

    return 1;
}

static void directory_set_name(
    char destination[MINIRV_FS_NAME_MAX],
    const char *name,
    usize name_length)
{
    usize index;

    directory_zero(destination, MINIRV_FS_NAME_MAX);
    for (index = 0U; index < name_length; index++)
    {
        destination[index] = name[index];
    }
}

static i32 directory_validate_locked(
    const struct minirv_inode *directory)
{
    if (
        directory->type != MINIRV_INODE_DIRECTORY)
    {
        return MINIRV_ENOTDIR;
    }
    if (
        directory->size % sizeof(struct minirv_dir_entry) != 0U ||
        (u64)directory->size > MINIRV_FS_MAX_FILE_SIZE)
    {
        return MINIRV_EINVAL;
    }

    return MINIRV_OK;
}

static i32 directory_entry_validate(
    const struct minirv_dir_entry *entry)
{
    const struct minirv_superblock *superblock;

    if (entry->inode_number == 0U)
    {
        return MINIRV_OK;
    }

    superblock = filesystem_get_superblock();
    if (
        superblock == 0 ||
        entry->inode_number >= superblock->inode_count)
    {
        return MINIRV_EINVAL;
    }

    return directory_disk_name_validate(entry->name);
}

static usize directory_disk_name_length(
    const char name[MINIRV_FS_NAME_MAX])
{
    usize length;

    for (length = 0U; length < MINIRV_FS_NAME_MAX; length++)
    {
        if (name[length] == '\0')
        {
            break;
        }
    }
    return length;
}

static i32 directory_read_entry(
    struct minirv_inode *directory,
    u64 offset,
    struct minirv_dir_entry *entry)
{
    isize bytes_read;

    bytes_read = inode_read(
        directory,
        entry,
        sizeof(*entry),
        offset);
    if (bytes_read < 0)
    {
        return (i32)bytes_read;
    }
    if ((usize)bytes_read != sizeof(*entry))
    {
        return MINIRV_EIO;
    }

    return directory_entry_validate(entry);
}

i32 directory_lookup(
    struct minirv_inode *directory,
    const char *name,
    usize name_length,
    struct minirv_inode **result)
{
    struct minirv_dir_entry entry;
    struct minirv_inode *target;
    u64 offset;
    i32 status;

    if (result == 0)
    {
        return MINIRV_EINVAL;
    }
    status = directory_name_validate(name, name_length);
    if (status < 0)
    {
        return status;
    }

    status = inode_lock(directory);
    if (status < 0)
    {
        return status;
    }
    status = directory_validate_locked(directory);
    if (status < 0)
    {
        inode_unlock(directory);
        return status;
    }

    for (
        offset = 0U;
        offset < (u64)directory->size;
        offset += sizeof(entry))
    {
        status = directory_read_entry(directory, offset, &entry);
        if (status < 0)
        {
            inode_unlock(directory);
            return status;
        }
        if (
            entry.inode_number != 0U &&
            directory_name_matches(entry.name, name, name_length) != 0)
        {
            status = inode_get(entry.inode_number, &target);
            inode_unlock(directory);
            if (status < 0)
            {
                return status;
            }

            status = inode_lock(target);
            if (status < 0)
            {
                (void)inode_put(target);
                return status;
            }
            inode_unlock(target);
            *result = target;
            return MINIRV_OK;
        }
    }

    inode_unlock(directory);
    return MINIRV_ENOENT;
}

i32 directory_enumerate(
    struct minirv_inode *directory,
    u32 visible_index,
    struct directory_entry_info *result)
{
    struct minirv_dir_entry entry;
    usize name_length;
    usize index;
    u64 offset;
    u32 current_index;
    i32 status;

    if (result == 0)
    {
        return MINIRV_EINVAL;
    }
    status = inode_lock(directory);
    if (status < 0)
    {
        return status;
    }
    status = directory_validate_locked(directory);
    if (status < 0)
    {
        inode_unlock(directory);
        return status;
    }

    current_index = 0U;
    for (offset = 0U; offset < (u64)directory->size; offset += sizeof(entry))
    {
        status = directory_read_entry(directory, offset, &entry);
        if (status < 0)
        {
            inode_unlock(directory);
            return status;
        }
        if (entry.inode_number == 0U)
        {
            continue;
        }
        name_length = directory_disk_name_length(entry.name);
        if (directory_name_is_special(entry.name, name_length) != 0)
        {
            continue;
        }
        if (current_index != visible_index)
        {
            current_index++;
            continue;
        }

        result->inode_number = entry.inode_number;
        result->name_length = name_length;
        for (index = 0U; index < MINIRV_FS_NAME_MAX; index++)
        {
            result->name[index] = entry.name[index];
        }
        inode_unlock(directory);
        return 1;
    }

    inode_unlock(directory);
    return 0;
}

i32 directory_insert(
    struct minirv_inode *directory,
    const char *name,
    usize name_length,
    struct minirv_inode *target)
{
    struct minirv_dir_entry entry;
    u64 offset;
    u64 empty_offset;
    i32 status;

    status = directory_name_validate(name, name_length);
    if (
        status < 0 ||
        directory_name_is_special(name, name_length) != 0)
    {
        return MINIRV_EINVAL;
    }
    status = inode_duplicate(target);
    if (status < 0)
    {
        return status;
    }

    status = inode_lock(target);
    if (status < 0)
    {
        (void)inode_put(target);
        return status;
    }
    inode_unlock(target);

    status = inode_lock(directory);
    if (status < 0)
    {
        (void)inode_put(target);
        return status;
    }
    status = directory_validate_locked(directory);
    if (status < 0)
    {
        inode_unlock(directory);
        (void)inode_put(target);
        return status;
    }

    empty_offset = (u64)directory->size;
    for (
        offset = 0U;
        offset < (u64)directory->size;
        offset += sizeof(entry))
    {
        status = directory_read_entry(directory, offset, &entry);
        if (status < 0)
        {
            inode_unlock(directory);
            (void)inode_put(target);
            return status;
        }
        if (
            entry.inode_number != 0U &&
            directory_name_matches(entry.name, name, name_length) != 0)
        {
            inode_unlock(directory);
            (void)inode_put(target);
            return MINIRV_EEXIST;
        }
        if (
            entry.inode_number == 0U &&
            empty_offset == (u64)directory->size)
        {
            empty_offset = offset;
        }
    }

    directory_zero(&entry, sizeof(entry));
    entry.inode_number = target->number;
    directory_set_name(entry.name, name, name_length);

    status = (i32)inode_write(
        directory,
        &entry,
        sizeof(entry),
        empty_offset);
    inode_unlock(directory);
    (void)inode_put(target);

    if (status < 0)
    {
        return status;
    }
    if ((usize)status != sizeof(entry))
    {
        return MINIRV_EIO;
    }
    return MINIRV_OK;
}

i32 directory_remove(
    struct minirv_inode *directory,
    const char *name,
    usize name_length,
    struct minirv_inode **result)
{
    struct minirv_dir_entry entry;
    struct minirv_dir_entry empty_entry;
    struct minirv_inode *target;
    u64 offset;
    u64 found_offset;
    u32 found_inode_number;
    i32 status;

    if (result == 0)
    {
        return MINIRV_EINVAL;
    }
    status = directory_name_validate(name, name_length);
    if (
        status < 0 ||
        directory_name_is_special(name, name_length) != 0)
    {
        return MINIRV_EINVAL;
    }

    status = inode_lock(directory);
    if (status < 0)
    {
        return status;
    }
    status = directory_validate_locked(directory);
    if (status < 0)
    {
        inode_unlock(directory);
        return status;
    }

    target = 0;
    found_offset = 0U;
    found_inode_number = 0U;
    for (
        offset = 0U;
        offset < (u64)directory->size;
        offset += sizeof(entry))
    {
        status = directory_read_entry(directory, offset, &entry);
        if (status < 0)
        {
            inode_unlock(directory);
            return status;
        }
        if (
            entry.inode_number != 0U &&
            directory_name_matches(entry.name, name, name_length) != 0)
        {
            status = inode_get(entry.inode_number, &target);
            if (status < 0)
            {
                inode_unlock(directory);
                return status;
            }
            found_offset = offset;
            found_inode_number = entry.inode_number;
            break;
        }
    }

    inode_unlock(directory);
    if (target == 0)
    {
        return MINIRV_ENOENT;
    }

    status = inode_lock(target);
    if (status < 0)
    {
        (void)inode_put(target);
        return status;
    }
    inode_unlock(target);

    /*
     * 目标验证期间没有持有目录锁。重新锁定后必须复核原槽，避免并发
     * remove/insert 使 offset 指向另一个目录项。
     */
    status = inode_lock(directory);
    if (status < 0)
    {
        (void)inode_put(target);
        return status;
    }
    status = directory_validate_locked(directory);
    if (status < 0)
    {
        inode_unlock(directory);
        (void)inode_put(target);
        return status;
    }
    if (found_offset >= (u64)directory->size)
    {
        inode_unlock(directory);
        (void)inode_put(target);
        return MINIRV_EAGAIN;
    }

    status = directory_read_entry(directory, found_offset, &entry);
    if (
        status < 0 ||
        entry.inode_number != found_inode_number ||
        directory_name_matches(entry.name, name, name_length) == 0)
    {
        inode_unlock(directory);
        (void)inode_put(target);
        return status < 0 ? status : MINIRV_EAGAIN;
    }

    directory_zero(&empty_entry, sizeof(empty_entry));
    status = (i32)inode_write(
        directory,
        &empty_entry,
        sizeof(empty_entry),
        found_offset);
    inode_unlock(directory);
    if (status < 0)
    {
        (void)inode_put(target);
        return status;
    }
    if ((usize)status != sizeof(empty_entry))
    {
        (void)inode_put(target);
        return MINIRV_EIO;
    }

    *result = target;
    return MINIRV_OK;
}

i32 directory_is_empty(
    struct minirv_inode *directory,
    i32 *empty)
{
    struct minirv_dir_entry entry;
    u64 offset;
    i32 status;

    if (empty == 0)
    {
        return MINIRV_EINVAL;
    }

    status = inode_lock(directory);
    if (status < 0)
    {
        return status;
    }
    status = directory_validate_locked(directory);
    if (status < 0)
    {
        inode_unlock(directory);
        return status;
    }

    for (
        offset = 0U;
        offset < (u64)directory->size;
        offset += sizeof(entry))
    {
        status = directory_read_entry(directory, offset, &entry);
        if (status < 0)
        {
            inode_unlock(directory);
            return status;
        }
        if (
            entry.inode_number != 0U &&
            directory_name_is_special(
                entry.name,
                entry.name[1] == '\0' ? 1U : 2U) == 0)
        {
            inode_unlock(directory);
            *empty = 0;
            return MINIRV_OK;
        }
    }

    inode_unlock(directory);
    *empty = 1;
    return MINIRV_OK;
}

i32 directory_initialize(
    struct minirv_inode *directory,
    struct minirv_inode *parent)
{
    struct minirv_dir_entry entries[2];
    i32 status;

    status = inode_duplicate(parent);
    if (status < 0)
    {
        return status;
    }
    status = inode_lock(parent);
    if (status < 0)
    {
        (void)inode_put(parent);
        return status;
    }
    if (parent->type != MINIRV_INODE_DIRECTORY)
    {
        inode_unlock(parent);
        (void)inode_put(parent);
        return MINIRV_EINVAL;
    }
    inode_unlock(parent);

    status = inode_lock(directory);
    if (status < 0)
    {
        (void)inode_put(parent);
        return status;
    }
    status = directory_validate_locked(directory);
    if (status < 0)
    {
        inode_unlock(directory);
        (void)inode_put(parent);
        return status;
    }
    if (directory->size != 0U)
    {
        inode_unlock(directory);
        (void)inode_put(parent);
        return MINIRV_EEXIST;
    }

    directory_zero(entries, sizeof(entries));
    entries[0].inode_number = directory->number;
    directory_set_name(entries[0].name, ".", 1U);
    entries[1].inode_number = parent->number;
    directory_set_name(entries[1].name, "..", 2U);

    status = (i32)inode_write(
        directory,
        entries,
        sizeof(entries),
        0U);
    inode_unlock(directory);
    (void)inode_put(parent);

    if (status < 0)
    {
        return status;
    }
    if ((usize)status != sizeof(entries))
    {
        return MINIRV_EIO;
    }
    return MINIRV_OK;
}
