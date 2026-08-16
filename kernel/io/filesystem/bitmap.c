#include "../../include/base/error.h"
#include "../../include/base/types.h"
#include "../buffer_cache/buffer_cache_internal.h"
#include "../fs_journal/journal_internal.h"
#include "bitmap_internal.h"
#include "superblock_internal.h"

static struct minirv_bitmap_state bitmap_state;

static i32 bitmap_get_bit(
    const u8 *bitmap,
    u32 bit_index)
{
    u32 byte_index;
    u32 offset;

    byte_index = bit_index / 8U;
    offset = bit_index % 8U;

    return (i32)((bitmap[byte_index] >> offset) & 1U);
}

static void bitmap_set_bit(
    u8 *bitmap,
    u32 bit_index)
{
    u32 byte_index;
    u32 offset;

    byte_index = bit_index / 8U;
    offset = bit_index % 8U;
    bitmap[byte_index] |= (u8)(1U << offset);
}

static void bitmap_clear_bit(
    u8 *bitmap,
    u32 bit_index)
{
    u32 byte_index;
    u32 offset;

    byte_index = bit_index / 8U;
    offset = bit_index % 8U;
    bitmap[byte_index] &= (u8)~(u8)(1U << offset);
}

/*
 * mkfs 冻结格式使用绝对块号：bitmap bit N 对应磁盘 block N。
 */
static i32 bitmap_locate_block(
    u32 block_number,
    u32 *bitmap_block,
    u32 *bit_in_block)
{
    u32 bitmap_index;

    if (bitmap_state.initialized == 0)
    {
        return MINIRV_EAGAIN;
    }

    if (bitmap_block == 0 || bit_in_block == 0)
    {
        return MINIRV_EINVAL;
    }

    if (block_number >= bitmap_state.total_blocks)
    {
        return MINIRV_EINVAL;
    }

    bitmap_index =
        block_number / MINIRV_BITMAP_BITS_PER_BLOCK;

    if (bitmap_index >= bitmap_state.block_count)
    {
        return MINIRV_EINVAL;
    }

    *bitmap_block = bitmap_state.start_block + bitmap_index;
    *bit_in_block =
        block_number % MINIRV_BITMAP_BITS_PER_BLOCK;

    return MINIRV_OK;
}

static i32 bitmap_data_block_is_valid(u32 block_number)
{
    if (bitmap_state.initialized == 0)
    {
        return MINIRV_EAGAIN;
    }

    if (
        block_number < bitmap_state.data_start ||
        block_number - bitmap_state.data_start >=
            bitmap_state.data_blocks)
    {
        return MINIRV_EINVAL;
    }

    return MINIRV_OK;
}

i32 bitmap_init(void)
{
    const struct minirv_superblock *superblock;
    u64 bitmap_capacity;

    bitmap_state.initialized = 0;
    superblock = filesystem_get_superblock();

    if (superblock == 0)
    {
        return MINIRV_EAGAIN;
    }

    bitmap_capacity =
        (u64)superblock->bitmap_blocks *
        (u64)MINIRV_BITMAP_BITS_PER_BLOCK;

    if (
        superblock->bitmap_blocks == 0U ||
        superblock->data_start >= superblock->total_blocks ||
        superblock->data_blocks !=
            superblock->total_blocks - superblock->data_start ||
        bitmap_capacity < (u64)superblock->total_blocks)
    {
        return MINIRV_EINVAL;
    }

    bitmap_state.start_block = superblock->bitmap_start;
    bitmap_state.block_count = superblock->bitmap_blocks;
    bitmap_state.data_start = superblock->data_start;
    bitmap_state.data_blocks = superblock->data_blocks;
    bitmap_state.total_blocks = superblock->total_blocks;
    bitmap_state.initialized = 1;

    return MINIRV_OK;
}

i32 bitmap_test(u32 block_number)
{
    struct minirv_buffer *buffer;
    u32 bitmap_block;
    u32 bit_in_block;
    i32 result;

    result = bitmap_data_block_is_valid(block_number);
    if (result < 0)
    {
        return result;
    }

    result = bitmap_locate_block(
        block_number,
        &bitmap_block,
        &bit_in_block);
    if (result < 0)
    {
        return result;
    }

    buffer = buffer_read(bitmap_block);
    if (buffer == 0)
    {
        return MINIRV_EBUSY;
    }

    result = bitmap_get_bit(buffer->data, bit_in_block);
    buffer_release(buffer);

    return result;
}

i32 bitmap_alloc(u32 *block_number)
{
    struct minirv_buffer *buffer;
    u64 region_start;
    u64 region_end;
    u64 scan_start;
    u32 bitmap_index;
    u32 block;
    u32 bit_in_block;
    i32 result;

    if (bitmap_state.initialized == 0)
    {
        return MINIRV_EAGAIN;
    }

    if (block_number == 0)
    {
        return MINIRV_EINVAL;
    }

    /* data_start 是 mkfs 固定分配给根目录的数据块，不参与分配。 */
    scan_start = (u64)bitmap_state.data_start + 1U;

    for (
        bitmap_index =
            bitmap_state.data_start /
            MINIRV_BITMAP_BITS_PER_BLOCK;
        bitmap_index < bitmap_state.block_count;
        bitmap_index++)
    {
        region_start =
            (u64)bitmap_index *
            (u64)MINIRV_BITMAP_BITS_PER_BLOCK;
        region_end =
            region_start +
            (u64)MINIRV_BITMAP_BITS_PER_BLOCK;

        if (region_end > (u64)bitmap_state.total_blocks)
        {
            region_end = (u64)bitmap_state.total_blocks;
        }

        if (region_end <= scan_start)
        {
            continue;
        }

        buffer = buffer_read(
            bitmap_state.start_block + bitmap_index);
        if (buffer == 0)
        {
            return MINIRV_EBUSY;
        }

        if (region_start < scan_start)
        {
            region_start = scan_start;
        }

        for (block = (u32)region_start;
             (u64)block < region_end;
             block++)
        {
            bit_in_block =
                block % MINIRV_BITMAP_BITS_PER_BLOCK;

            if (bitmap_get_bit(buffer->data, bit_in_block) == 0)
            {
                bitmap_set_bit(buffer->data, bit_in_block);
                result = journal_mark_dirty(buffer);

                if (result < 0)
                {
                    bitmap_clear_bit(buffer->data, bit_in_block);
                    buffer_release(buffer);
                    return result;
                }

                buffer_release(buffer);
                *block_number = block;
                return MINIRV_OK;
            }
        }

        buffer_release(buffer);
    }

    return MINIRV_ENOSPC;
}

i32 bitmap_free(u32 block_number)
{
    struct minirv_buffer *buffer;
    u32 bitmap_block;
    u32 bit_in_block;
    i32 result;

    result = bitmap_data_block_is_valid(block_number);
    if (result < 0)
    {
        return result;
    }

    /* 根目录的初始数据块由 mkfs 固定占用，不允许交给分配器释放。 */
    if (block_number == bitmap_state.data_start)
    {
        return MINIRV_EINVAL;
    }

    result = bitmap_locate_block(
        block_number,
        &bitmap_block,
        &bit_in_block);
    if (result < 0)
    {
        return result;
    }

    buffer = buffer_read(bitmap_block);
    if (buffer == 0)
    {
        return MINIRV_EBUSY;
    }

    if (bitmap_get_bit(buffer->data, bit_in_block) == 0)
    {
        buffer_release(buffer);
        return MINIRV_EINVAL;
    }

    bitmap_clear_bit(buffer->data, bit_in_block);
    result = journal_mark_dirty(buffer);

    if (result < 0)
    {
        bitmap_set_bit(buffer->data, bit_in_block);
        buffer_release(buffer);
        return result;
    }

    buffer_release(buffer);
    return MINIRV_OK;
}

/* 只写回 bitmap 区对应的缓存块，不刷新其他文件系统数据。 */
i32 bitmap_flush(void)
{
    struct minirv_buffer *buffer;
    u32 index;
    i32 result;
    i32 final_result;

    if (bitmap_state.initialized == 0)
    {
        return MINIRV_EAGAIN;
    }

    final_result = MINIRV_OK;

    for (index = 0U; index < bitmap_state.block_count; index++)
    {
        buffer = buffer_read(bitmap_state.start_block + index);
        if (buffer == 0)
        {
            if (final_result == MINIRV_OK)
            {
                final_result = MINIRV_EBUSY;
            }
            continue;
        }

        if (buffer->dirty != 0)
        {
            result = buffer_write(buffer);
            if (result < 0 && final_result == MINIRV_OK)
            {
                final_result = result;
            }
        }

        buffer_release(buffer);
    }

    return final_result;
}
