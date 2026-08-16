#include "../../include/api/io/storage.h"
#include "../../include/base/error.h"
#include "../../include/base/types.h"
#include "../buffer_cache/buffer_cache_internal.h"
#include "../fs_journal/journal_internal.h"
#include "bitmap_internal.h"
#include "fs_format.h"
#include "superblock_internal.h"

#define MINIRV_SUPERBLOCK_BLOCK 1U

static struct minirv_superblock
    loaded_superblock;

static i32 superblock_loaded;

/*
 * 内核内存复制。
 *
 * 如果项目已有 memory_copy/memcpy，请直接使用已有实现，
 * 并删除本地函数。
 */
static void superblock_copy_memory(
    void *destination,
    const void *source,
    usize length)
{
    u8 *destination_bytes;
    const u8 *source_bytes;
    usize index;

    destination_bytes = (u8 *)destination;
    source_bytes = (const u8 *)source;

    for (index = 0; index < length; index++)
    {
        destination_bytes[index] =
            source_bytes[index];
    }
}

/*
 * 验证超级块字段是否与当前内核格式一致。
 */
static i32 validate_superblock(
    const struct minirv_superblock *superblock)
{
    u64 inode_capacity;

    if (
        superblock->magic !=
        MINIRV_FS_MAGIC)
    {
        return MINIRV_EINVAL;
    }

    if (
        superblock->format_version !=
        MINIRV_FS_FORMAT_VERSION)
    {
        return MINIRV_EINVAL;
    }

    if (
        superblock->block_size !=
        MINIRV_FS_BLOCK_SIZE)
    {
        return MINIRV_EINVAL;
    }

    if (
        superblock->inode_count <=
        MINIRV_FS_ROOT_INODE)
    {
        return MINIRV_EINVAL;
    }

    if (superblock->inode_start != 2U)
    {
        return MINIRV_EINVAL;
    }

    inode_capacity =
        (u64)superblock->inode_blocks *
        ((u64)MINIRV_FS_BLOCK_SIZE /
         (u64)sizeof(struct minirv_disk_inode));

    if (
        superblock->inode_blocks == 0U ||
        inode_capacity < (u64)superblock->inode_count)
    {
        return MINIRV_EINVAL;
    }

    if (
        superblock->bitmap_start !=
        (u64)superblock->inode_start +
            (u64)superblock->inode_blocks)
    {
        return MINIRV_EINVAL;
    }

    if (
        superblock->journal_start !=
        (u64)superblock->bitmap_start +
            (u64)superblock->bitmap_blocks)
    {
        return MINIRV_EINVAL;
    }

    if (
        superblock->journal_blocks !=
            MINIRV_FS_JOURNAL_BLOCKS ||
        superblock->data_start !=
            (u64)superblock->journal_start +
                (u64)superblock->journal_blocks)
    {
        return MINIRV_EINVAL;
    }

    if (
        superblock->data_start >=
        superblock->total_blocks)
    {
        return MINIRV_EINVAL;
    }

    if (
        superblock->data_blocks !=
        superblock->total_blocks -
            superblock->data_start)
    {
        return MINIRV_EINVAL;
    }

    if (
        (u64)superblock->total_blocks >
        block_device_capacity_blocks())
    {
        return MINIRV_EINVAL;
    }

    return MINIRV_OK;
}

/*
 * 从 Block Cache 加载 Superblock。
 */
i32 filesystem_load_superblock(void)
{
    struct minirv_buffer *buffer;
    i32 result;

    superblock_loaded = 0;

    buffer = buffer_read(
        MINIRV_SUPERBLOCK_BLOCK);

    if (buffer == 0)
    {
        return MINIRV_EIO;
    }

    superblock_copy_memory(
        &loaded_superblock,
        buffer->data,
        sizeof(loaded_superblock));

    /*
     * 数据已经复制到 loaded_superblock，
     * 立即释放缓存块。
     */
    buffer_release(buffer);

    result = validate_superblock(
        &loaded_superblock);

    if (result < 0)
    {
        return result;
    }

    superblock_loaded = 1;

    return MINIRV_OK;
}

/*
 * 返回缓存的超级块。
 */
const struct minirv_superblock *
filesystem_get_superblock(void)
{
    if (superblock_loaded == 0)
    {
        return 0;
    }

    return &loaded_superblock;
}

i32 filesystem_init_early(void)
{
    i32 result;

    result = filesystem_load_superblock();
    if (result < 0)
    {
        return result;
    }

    result = journal_system_init(&loaded_superblock);
    if (result < 0)
    {
        return result;
    }

    return bitmap_init();
}
