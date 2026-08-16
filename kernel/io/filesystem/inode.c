#include "../../include/api/core/sync.h"
#include "../../include/base/error.h"
#include "../../include/base/types.h"
#include "../buffer_cache/buffer_cache_internal.h"
#include "../fs_journal/journal_internal.h"
#include "bitmap_internal.h"
#include "fs_format.h"
#include "inode_internal.h"
#include "superblock_internal.h"

struct minirv_inode_cache
{
    struct spinlock lock;
    struct sleeplock allocation_lock;
    struct minirv_inode entries[MINIRV_INODE_CACHE_COUNT];
    i32 initialized;
};

static struct minirv_inode_cache inode_cache;

static void inode_zero(void *destination, usize length)
{
    u8 *bytes;
    usize index;

    bytes = (u8 *)destination;
    for (index = 0U; index < length; index++)
    {
        bytes[index] = 0U;
    }
}

static void inode_copy(
    void *destination,
    const void *source,
    usize length)
{
    u8 *destination_bytes;
    const u8 *source_bytes;
    usize index;

    destination_bytes = (u8 *)destination;
    source_bytes = (const u8 *)source;
    for (index = 0U; index < length; index++)
    {
        destination_bytes[index] = source_bytes[index];
    }
}

static i32 inode_pointer_is_valid(
    const struct minirv_inode *inode)
{
    u32 index;

    if (inode == 0)
    {
        return 0;
    }

    for (index = 0U; index < MINIRV_INODE_CACHE_COUNT; index++)
    {
        if (inode == &inode_cache.entries[index])
        {
            return 1;
        }
    }

    return 0;
}

static i32 inode_number_is_valid(u32 inode_number)
{
    const struct minirv_superblock *superblock;

    superblock = filesystem_get_superblock();
    if (superblock == 0)
    {
        return MINIRV_EAGAIN;
    }

    if (
        inode_number == 0U ||
        inode_number >= superblock->inode_count)
    {
        return MINIRV_EINVAL;
    }

    return MINIRV_OK;
}

static i32 inode_data_block_is_valid(u32 block_number)
{
    const struct minirv_superblock *superblock;

    if (block_number == 0U)
    {
        return MINIRV_OK;
    }

    superblock = filesystem_get_superblock();
    if (
        superblock == 0 ||
        block_number < superblock->data_start ||
        block_number >= superblock->total_blocks)
    {
        return MINIRV_EINVAL;
    }

    return MINIRV_OK;
}

static i32 inode_disk_location(
    u32 inode_number,
    u32 *block_number,
    usize *offset)
{
    const struct minirv_superblock *superblock;
    u32 inodes_per_block;
    u32 block_index;

    if (block_number == 0 || offset == 0)
    {
        return MINIRV_EINVAL;
    }

    if (inode_number_is_valid(inode_number) < 0)
    {
        return MINIRV_EINVAL;
    }

    superblock = filesystem_get_superblock();
    inodes_per_block =
        MINIRV_FS_BLOCK_SIZE /
        (u32)sizeof(struct minirv_disk_inode);
    block_index = inode_number / inodes_per_block;

    if (block_index >= superblock->inode_blocks)
    {
        return MINIRV_EINVAL;
    }

    *block_number = superblock->inode_start + block_index;
    *offset =
        (usize)(inode_number % inodes_per_block) *
        sizeof(struct minirv_disk_inode);

    return MINIRV_OK;
}

static void inode_from_disk(
    struct minirv_inode *inode,
    const struct minirv_disk_inode *disk_inode)
{
    inode->type = disk_inode->type;
    inode->major = disk_inode->major;
    inode->minor = disk_inode->minor;
    inode->link_count = disk_inode->link_count;
    inode->size = disk_inode->size;
    inode_copy(
        inode->blocks,
        disk_inode->blocks,
        sizeof(inode->blocks));
}

static void inode_to_disk(
    const struct minirv_inode *inode,
    struct minirv_disk_inode *disk_inode)
{
    inode_zero(disk_inode, sizeof(*disk_inode));
    disk_inode->type = inode->type;
    disk_inode->major = inode->major;
    disk_inode->minor = inode->minor;
    disk_inode->link_count = inode->link_count;
    disk_inode->size = inode->size;
    inode_copy(
        disk_inode->blocks,
        inode->blocks,
        sizeof(disk_inode->blocks));
}

static i32 inode_read_disk(
    u32 inode_number,
    struct minirv_disk_inode *disk_inode)
{
    struct minirv_buffer *buffer;
    u32 block_number;
    usize offset;
    i32 result;

    if (disk_inode == 0)
    {
        return MINIRV_EINVAL;
    }

    result = inode_disk_location(inode_number, &block_number, &offset);
    if (result < 0)
    {
        return result;
    }

    buffer = buffer_read(block_number);
    if (buffer == 0)
    {
        return MINIRV_EBUSY;
    }

    inode_copy(
        disk_inode,
        buffer->data + offset,
        sizeof(*disk_inode));
    buffer_release(buffer);
    return MINIRV_OK;
}

static i32 inode_write_disk(
    u32 inode_number,
    const struct minirv_disk_inode *disk_inode)
{
    struct minirv_buffer *buffer;
    u32 block_number;
    usize offset;
    i32 result;

    result = inode_disk_location(inode_number, &block_number, &offset);
    if (result < 0)
    {
        return result;
    }

    buffer = buffer_read(block_number);
    if (buffer == 0)
    {
        return MINIRV_EBUSY;
    }

    inode_copy(
        buffer->data + offset,
        disk_inode,
        sizeof(*disk_inode));
    result = journal_mark_dirty(buffer);
    buffer_release(buffer);
    return result;
}

i32 inode_system_init(void)
{
    u32 index;

    inode_zero(&inode_cache, sizeof(inode_cache));
    spinlock_init(&inode_cache.lock, "inode-cache");
    sleeplock_init(&inode_cache.allocation_lock, "inode-allocation");

    for (index = 0U; index < MINIRV_INODE_CACHE_COUNT; index++)
    {
        sleeplock_init(
            &inode_cache.entries[index].lock,
            "inode");
    }

    inode_cache.initialized = 1;
    return MINIRV_OK;
}

i32 inode_get(
    u32 inode_number,
    struct minirv_inode **result)
{
    struct minirv_inode *empty;
    struct minirv_inode *current;
    u32 index;
    i32 validation;

    if (inode_cache.initialized == 0)
    {
        return MINIRV_EAGAIN;
    }
    if (result == 0)
    {
        return MINIRV_EINVAL;
    }

    validation = inode_number_is_valid(inode_number);
    if (validation < 0)
    {
        return validation;
    }

    empty = 0;
    spinlock_acquire(&inode_cache.lock);

    for (index = 0U; index < MINIRV_INODE_CACHE_COUNT; index++)
    {
        current = &inode_cache.entries[index];
        if (
            current->reference_count != 0U &&
            current->number == inode_number)
        {
            current->reference_count++;
            spinlock_release(&inode_cache.lock);
            *result = current;
            return MINIRV_OK;
        }

        if (empty == 0 && current->reference_count == 0U)
        {
            empty = current;
        }
    }

    if (empty == 0)
    {
        spinlock_release(&inode_cache.lock);
        return MINIRV_ENOMEM;
    }

    empty->number = inode_number;
    empty->reference_count = 1U;
    empty->valid = 0;
    empty->metadata_dirty = 0;
    empty->type = MINIRV_INODE_FREE;
    empty->major = 0U;
    empty->minor = 0U;
    empty->link_count = 0U;
    empty->size = 0U;
    inode_zero(empty->blocks, sizeof(empty->blocks));

    spinlock_release(&inode_cache.lock);
    *result = empty;
    return MINIRV_OK;
}

i32 inode_duplicate(struct minirv_inode *inode)
{
    if (inode_pointer_is_valid(inode) == 0)
    {
        return MINIRV_EINVAL;
    }

    spinlock_acquire(&inode_cache.lock);
    if (inode->reference_count == 0U)
    {
        spinlock_release(&inode_cache.lock);
        return MINIRV_EINVAL;
    }
    inode->reference_count++;
    spinlock_release(&inode_cache.lock);
    return MINIRV_OK;
}

i32 inode_reference_count_is(
    struct minirv_inode *inode,
    u32 expected)
{
    i32 matches;

    if (inode_pointer_is_valid(inode) == 0)
    {
        return MINIRV_EINVAL;
    }
    spinlock_acquire(&inode_cache.lock);
    matches = inode->reference_count == expected;
    spinlock_release(&inode_cache.lock);
    return matches;
}

i32 inode_put(struct minirv_inode *inode)
{
    if (inode_pointer_is_valid(inode) == 0)
    {
        return MINIRV_EINVAL;
    }

    spinlock_acquire(&inode_cache.lock);
    if (inode->reference_count == 0U)
    {
        spinlock_release(&inode_cache.lock);
        return MINIRV_EINVAL;
    }
    if (
        inode->reference_count == 1U &&
        inode->metadata_dirty != 0)
    {
        spinlock_release(&inode_cache.lock);
        return MINIRV_EBUSY;
    }
    inode->reference_count--;
    spinlock_release(&inode_cache.lock);
    return MINIRV_OK;
}

i32 inode_lock(struct minirv_inode *inode)
{
    struct minirv_disk_inode disk_inode;
    u32 index;
    i32 result;

    if (inode_pointer_is_valid(inode) == 0)
    {
        return MINIRV_EINVAL;
    }

    spinlock_acquire(&inode_cache.lock);
    if (inode->reference_count == 0U)
    {
        spinlock_release(&inode_cache.lock);
        return MINIRV_EINVAL;
    }
    spinlock_release(&inode_cache.lock);

    sleeplock_acquire(&inode->lock);
    if (inode->valid != 0)
    {
        return MINIRV_OK;
    }

    result = inode_read_disk(inode->number, &disk_inode);
    if (result < 0)
    {
        sleeplock_release(&inode->lock);
        return result;
    }
    if (
        disk_inode.type < MINIRV_INODE_DIRECTORY ||
        disk_inode.type > MINIRV_INODE_DEVICE ||
        (u64)disk_inode.size > MINIRV_FS_MAX_FILE_SIZE)
    {
        sleeplock_release(&inode->lock);
        return disk_inode.type == MINIRV_INODE_FREE
            ? MINIRV_ENOENT
            : MINIRV_EINVAL;
    }
    for (index = 0U; index < MINIRV_FS_BLOCK_POINTERS; index++)
    {
        if (inode_data_block_is_valid(disk_inode.blocks[index]) < 0)
        {
            sleeplock_release(&inode->lock);
            return MINIRV_EINVAL;
        }
    }

    inode_from_disk(inode, &disk_inode);
    inode->valid = 1;
    inode->metadata_dirty = 0;
    return MINIRV_OK;
}

void inode_unlock(struct minirv_inode *inode)
{
    if (inode_pointer_is_valid(inode) != 0)
    {
        sleeplock_release(&inode->lock);
    }
}

i32 inode_sync(struct minirv_inode *inode)
{
    struct minirv_disk_inode disk_inode;
    i32 result;

    if (
        inode_pointer_is_valid(inode) == 0 ||
        inode->valid == 0)
    {
        return MINIRV_EINVAL;
    }

    inode_to_disk(inode, &disk_inode);
    result = inode_write_disk(inode->number, &disk_inode);
    if (result == MINIRV_OK)
    {
        inode->metadata_dirty = 0;
    }
    return result;
}

i32 inode_allocate(
    u16 type,
    struct minirv_inode **result)
{
    const struct minirv_superblock *superblock;
    struct minirv_disk_inode disk_inode;
    struct minirv_inode *inode;
    u32 inode_number;
    i32 status;

    if (
        result == 0 ||
        type < MINIRV_INODE_DIRECTORY ||
        type > MINIRV_INODE_DEVICE)
    {
        return MINIRV_EINVAL;
    }
    if (inode_cache.initialized == 0)
    {
        return MINIRV_EAGAIN;
    }

    superblock = filesystem_get_superblock();
    if (superblock == 0)
    {
        return MINIRV_EAGAIN;
    }

    sleeplock_acquire(&inode_cache.allocation_lock);
    for (
        inode_number = MINIRV_FS_ROOT_INODE + 1U;
        inode_number < superblock->inode_count;
        inode_number++)
    {
        status = inode_read_disk(inode_number, &disk_inode);
        if (status < 0)
        {
            sleeplock_release(&inode_cache.allocation_lock);
            return status;
        }
        if (disk_inode.type != MINIRV_INODE_FREE)
        {
            continue;
        }

        inode_zero(&disk_inode, sizeof(disk_inode));
        disk_inode.type = type;
        status = inode_write_disk(inode_number, &disk_inode);
        if (status < 0)
        {
            sleeplock_release(&inode_cache.allocation_lock);
            return status;
        }

        status = inode_get(inode_number, &inode);
        if (status < 0)
        {
            inode_zero(&disk_inode, sizeof(disk_inode));
            (void)inode_write_disk(inode_number, &disk_inode);
            sleeplock_release(&inode_cache.allocation_lock);
            return status;
        }

        sleeplock_acquire(&inode->lock);
        inode_from_disk(inode, &disk_inode);
        inode->valid = 1;
        inode->metadata_dirty = 0;
        sleeplock_release(&inode->lock);

        sleeplock_release(&inode_cache.allocation_lock);
        *result = inode;
        return MINIRV_OK;
    }

    sleeplock_release(&inode_cache.allocation_lock);
    return MINIRV_ENOSPC;
}

static i32 inode_allocate_zeroed_block(u32 *block_number)
{
    struct minirv_buffer *buffer;
    i32 result;

    result = bitmap_alloc(block_number);
    if (result < 0)
    {
        return result;
    }

    buffer = buffer_read(*block_number);
    if (buffer == 0)
    {
        (void)bitmap_free(*block_number);
        return MINIRV_EBUSY;
    }

    inode_zero(buffer->data, MINIRV_FS_BLOCK_SIZE);
    result = journal_mark_dirty(buffer);
    buffer_release(buffer);
    if (result < 0)
    {
        (void)bitmap_free(*block_number);
        return result;
    }

    return MINIRV_OK;
}

/*
 * Bitmap 释放前先清除该块可能残留的 dirty 状态，防止缓存后续把旧内容
 * 写入已经重新分配给其他 inode 的块。
 */
static i32 inode_prepare_block_for_free(u32 block_number)
{
    struct minirv_buffer *buffer;
    i32 result;

    buffer = buffer_read(block_number);
    if (buffer == 0)
    {
        return MINIRV_EBUSY;
    }

    result = MINIRV_OK;
    if (buffer->dirty != 0)
    {
        result = buffer_write(buffer);
    }
    buffer_release(buffer);
    return result;
}

static i32 inode_map_block(
    struct minirv_inode *inode,
    u32 file_block,
    i32 allocate,
    u32 *block_number)
{
    struct minirv_buffer *indirect;
    u32 *entries;
    u32 index;
    u32 allocated;
    i32 new_indirect;
    i32 result;

    if (block_number == 0 || file_block >= MINIRV_FS_MAX_FILE_BLOCKS)
    {
        return MINIRV_EINVAL;
    }

    if (file_block < MINIRV_FS_DIRECT_BLOCKS)
    {
        if (inode->blocks[file_block] == 0U && allocate != 0)
        {
            result = inode_allocate_zeroed_block(&allocated);
            if (result < 0)
            {
                return result;
            }
            inode->blocks[file_block] = allocated;
            inode->metadata_dirty = 1;
        }
        *block_number = inode->blocks[file_block];
        if (inode_data_block_is_valid(*block_number) < 0)
        {
            return MINIRV_EINVAL;
        }
        return MINIRV_OK;
    }

    index = file_block - MINIRV_FS_DIRECT_BLOCKS;
    new_indirect = 0;
    if (
        inode->blocks[MINIRV_FS_DIRECT_BLOCKS] == 0U &&
        allocate != 0)
    {
        result = inode_allocate_zeroed_block(&allocated);
        if (result < 0)
        {
            return result;
        }
        inode->blocks[MINIRV_FS_DIRECT_BLOCKS] = allocated;
        inode->metadata_dirty = 1;
        new_indirect = 1;
    }

    if (inode->blocks[MINIRV_FS_DIRECT_BLOCKS] == 0U)
    {
        *block_number = 0U;
        return MINIRV_OK;
    }

    indirect = buffer_read(inode->blocks[MINIRV_FS_DIRECT_BLOCKS]);
    if (indirect == 0)
    {
        if (new_indirect != 0)
        {
            (void)bitmap_free(
                inode->blocks[MINIRV_FS_DIRECT_BLOCKS]);
            inode->blocks[MINIRV_FS_DIRECT_BLOCKS] = 0U;
        }
        return MINIRV_EBUSY;
    }
    entries = (u32 *)indirect->data;

    if (entries[index] == 0U && allocate != 0)
    {
        result = inode_allocate_zeroed_block(&allocated);
        if (result < 0)
        {
            buffer_release(indirect);
            if (new_indirect != 0)
            {
                (void)inode_prepare_block_for_free(
                    inode->blocks[MINIRV_FS_DIRECT_BLOCKS]);
                (void)bitmap_free(
                    inode->blocks[MINIRV_FS_DIRECT_BLOCKS]);
                inode->blocks[MINIRV_FS_DIRECT_BLOCKS] = 0U;
            }
            return result;
        }
        entries[index] = allocated;
        result = journal_mark_dirty(indirect);
        if (result < 0)
        {
            entries[index] = 0U;
            (void)bitmap_free(allocated);
            buffer_release(indirect);
            return result;
        }
    }

    *block_number = entries[index];
    if (inode_data_block_is_valid(*block_number) < 0)
    {
        buffer_release(indirect);
        return MINIRV_EINVAL;
    }
    buffer_release(indirect);
    return MINIRV_OK;
}

isize inode_read(
    struct minirv_inode *inode,
    void *destination,
    usize length,
    u64 offset)
{
    struct minirv_buffer *buffer;
    u8 *output;
    usize completed;
    usize chunk;
    u32 file_block;
    u32 block_number;
    u32 block_offset;
    i32 result;

    if (
        inode_pointer_is_valid(inode) == 0 ||
        inode->valid == 0 ||
        destination == 0)
    {
        return MINIRV_EINVAL;
    }
    if (length == 0U || offset >= (u64)inode->size)
    {
        return 0;
    }
    if ((u64)length > (u64)inode->size - offset)
    {
        length = (usize)((u64)inode->size - offset);
    }

    output = (u8 *)destination;
    completed = 0U;
    while (completed < length)
    {
        file_block = (u32)(offset / MINIRV_FS_BLOCK_SIZE);
        block_offset = (u32)(offset % MINIRV_FS_BLOCK_SIZE);
        chunk = MINIRV_FS_BLOCK_SIZE - block_offset;
        if (chunk > length - completed)
        {
            chunk = length - completed;
        }

        result = inode_map_block(
            inode, file_block, 0, &block_number);
        if (result < 0)
        {
            return completed != 0U ? (isize)completed : result;
        }

        if (block_number == 0U)
        {
            inode_zero(output + completed, chunk);
        }
        else
        {
            buffer = buffer_read(block_number);
            if (buffer == 0)
            {
                return completed != 0U
                    ? (isize)completed
                    : MINIRV_EBUSY;
            }
            inode_copy(
                output + completed,
                buffer->data + block_offset,
                chunk);
            buffer_release(buffer);
        }

        completed += chunk;
        offset += chunk;
    }

    return (isize)completed;
}

isize inode_write(
    struct minirv_inode *inode,
    const void *source,
    usize length,
    u64 offset)
{
    struct minirv_buffer *buffer;
    const u8 *input;
    usize completed;
    usize chunk;
    u64 end;
    u32 file_block;
    u32 block_number;
    u32 block_offset;
    i32 result;

    if (
        inode_pointer_is_valid(inode) == 0 ||
        inode->valid == 0 ||
        source == 0)
    {
        return MINIRV_EINVAL;
    }
    if (offset > (u64)inode->size)
    {
        return MINIRV_EINVAL;
    }
    if ((u64)length > MINIRV_FS_MAX_FILE_SIZE - offset)
    {
        return MINIRV_ENOSPC;
    }
    if (length == 0U)
    {
        return 0;
    }

    end = offset + (u64)length;
    input = (const u8 *)source;
    completed = 0U;
    while (completed < length)
    {
        file_block = (u32)(offset / MINIRV_FS_BLOCK_SIZE);
        block_offset = (u32)(offset % MINIRV_FS_BLOCK_SIZE);
        chunk = MINIRV_FS_BLOCK_SIZE - block_offset;
        if (chunk > length - completed)
        {
            chunk = length - completed;
        }

        result = inode_map_block(
            inode, file_block, 1, &block_number);
        if (result < 0)
        {
            break;
        }

        buffer = buffer_read(block_number);
        if (buffer == 0)
        {
            result = MINIRV_EBUSY;
            break;
        }
        inode_copy(
            buffer->data + block_offset,
            input + completed,
            chunk);
        result = journal_mark_dirty(buffer);
        buffer_release(buffer);
        if (result < 0)
        {
            break;
        }

        completed += chunk;
        offset += chunk;
    }

    if (offset > (u64)inode->size)
    {
        inode->size = (u32)offset;
        inode->metadata_dirty = 1;
    }
    if (inode->metadata_dirty != 0)
    {
        result = inode_sync(inode);
        if (result < 0 && completed == 0U)
        {
            return result;
        }
    }

    if (completed != 0U)
    {
        return (isize)completed;
    }
    if (end == offset)
    {
        return 0;
    }
    return result;
}

i32 inode_truncate(struct minirv_inode *inode)
{
    struct minirv_buffer *indirect;
    u32 *entries;
    u32 indirect_block;
    u32 index;
    i32 result;

    if (
        inode_pointer_is_valid(inode) == 0 ||
        inode->valid == 0)
    {
        return MINIRV_EINVAL;
    }

    for (index = 0U; index < MINIRV_FS_DIRECT_BLOCKS; index++)
    {
        if (inode->blocks[index] != 0U)
        {
            result = inode_prepare_block_for_free(
                inode->blocks[index]);
            if (result < 0)
            {
                return result;
            }
            result = bitmap_free(inode->blocks[index]);
            if (result < 0)
            {
                return result;
            }
            inode->blocks[index] = 0U;
            inode->metadata_dirty = 1;
        }
    }

    indirect_block = inode->blocks[MINIRV_FS_DIRECT_BLOCKS];
    if (indirect_block != 0U)
    {
        indirect = buffer_read(indirect_block);
        if (indirect == 0)
        {
            return MINIRV_EBUSY;
        }
        entries = (u32 *)indirect->data;
        for (index = 0U; index < MINIRV_FS_INDIRECT_BLOCKS; index++)
        {
            if (entries[index] != 0U)
            {
                result = inode_prepare_block_for_free(entries[index]);
                if (result < 0)
                {
                    buffer_release(indirect);
                    return result;
                }
                result = bitmap_free(entries[index]);
                if (result < 0)
                {
                    buffer_release(indirect);
                    return result;
                }
                entries[index] = 0U;
            }
        }
        if (indirect->dirty != 0)
        {
            result = buffer_write(indirect);
            if (result < 0)
            {
                buffer_release(indirect);
                return result;
            }
        }
        buffer_release(indirect);

        result = bitmap_free(indirect_block);
        if (result < 0)
        {
            return result;
        }
        inode->blocks[MINIRV_FS_DIRECT_BLOCKS] = 0U;
        inode->metadata_dirty = 1;
    }

    inode->size = 0U;
    inode->metadata_dirty = 1;
    return inode_sync(inode);
}

i32 inode_free(struct minirv_inode *inode)
{
    i32 result;

    if (
        inode_pointer_is_valid(inode) == 0 ||
        inode->valid == 0 ||
        inode->number == MINIRV_FS_ROOT_INODE ||
        inode->link_count != 0U)
    {
        return MINIRV_EINVAL;
    }

    spinlock_acquire(&inode_cache.lock);
    if (inode->reference_count != 1U)
    {
        spinlock_release(&inode_cache.lock);
        return MINIRV_EBUSY;
    }
    spinlock_release(&inode_cache.lock);

    result = inode_truncate(inode);
    if (result < 0)
    {
        return result;
    }

    inode->type = MINIRV_INODE_FREE;
    inode->major = 0U;
    inode->minor = 0U;
    inode->link_count = 0U;
    inode->metadata_dirty = 1;
    return inode_sync(inode);
}

i32 filesystem_init_late(void)
{
    struct minirv_inode *root;
    i32 result;

    result = inode_system_init();
    if (result < 0)
    {
        return result;
    }

    result = inode_get(MINIRV_FS_ROOT_INODE, &root);
    if (result < 0)
    {
        return result;
    }
    result = inode_lock(root);
    if (result < 0)
    {
        (void)inode_put(root);
        return result;
    }
    if (root->type != MINIRV_INODE_DIRECTORY)
    {
        inode_unlock(root);
        (void)inode_put(root);
        return MINIRV_EINVAL;
    }

    inode_unlock(root);
    return inode_put(root);
}
