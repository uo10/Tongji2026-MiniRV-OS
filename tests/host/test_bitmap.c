#include <stdio.h>
#include <string.h>

#include "../../kernel/include/base/error.h"
#include "../../kernel/io/buffer_cache/buffer_cache_internal.h"
#include "../../kernel/io/filesystem/bitmap_internal.h"
#include "mocks/mock_block_device.h"
#include "mocks/mock_superblock.h"
#include "test_utils.h"

#define TEST_BITMAP_START 15U
#define TEST_DATA_START 17U
#define TEST_TOTAL_BLOCKS 9000U

static void set_absolute_bit(
    u8 blocks[2][MINIRV_FS_BLOCK_SIZE],
    u32 block_number)
{
    u32 bitmap_index;
    u32 bit_in_block;

    bitmap_index = block_number / MINIRV_BITMAP_BITS_PER_BLOCK;
    bit_in_block = block_number % MINIRV_BITMAP_BITS_PER_BLOCK;
    blocks[bitmap_index][bit_in_block / 8U] |=
        (u8)(1U << (bit_in_block % 8U));
}

static void prepare_bitmap(
    u32 total_blocks,
    u32 data_start,
    u32 bitmap_blocks,
    i32 fill_data_blocks)
{
    struct minirv_superblock superblock;
    u8 blocks[2][MINIRV_FS_BLOCK_SIZE];
    u32 block;

    memset(&superblock, 0, sizeof(superblock));
    memset(blocks, 0, sizeof(blocks));

    superblock.total_blocks = total_blocks;
    superblock.bitmap_start = TEST_BITMAP_START;
    superblock.bitmap_blocks = bitmap_blocks;
    superblock.data_start = data_start;
    superblock.data_blocks = total_blocks - data_start;

    for (block = 0U; block <= data_start; block++)
    {
        set_absolute_bit(blocks, block);
    }

    if (fill_data_blocks != 0)
    {
        for (block = data_start + 1U; block < total_blocks; block++)
        {
            set_absolute_bit(blocks, block);
        }
    }

    mock_block_device_reset();
    mock_block_device_set_block(TEST_BITMAP_START, blocks[0]);
    if (bitmap_blocks > 1U)
    {
        mock_block_device_set_block(TEST_BITMAP_START + 1U, blocks[1]);
    }

    mock_superblock_set(&superblock);
    ASSERT_EQ(MINIRV_OK, buffer_cache_system_init());
    ASSERT_EQ(MINIRV_OK, bitmap_init());
}

static void test_requires_initialization(void)
{
    u32 block_number;

    TEST("bitmap operations require initialization");
    mock_superblock_clear();
    ASSERT_EQ(MINIRV_EAGAIN, bitmap_init());
    ASSERT_EQ(MINIRV_EAGAIN, bitmap_alloc(&block_number));
    ASSERT_EQ(MINIRV_EAGAIN, bitmap_test(TEST_DATA_START));
    ASSERT_EQ(MINIRV_EAGAIN, bitmap_flush());
}

static void test_absolute_block_allocation(void)
{
    u32 block_number;

    TEST("allocation uses mkfs absolute block numbering");
    prepare_bitmap(TEST_TOTAL_BLOCKS, TEST_DATA_START, 2U, 0);

    ASSERT_EQ(MINIRV_OK, bitmap_alloc(&block_number));
    ASSERT_EQ(TEST_DATA_START + 1U, block_number);
    ASSERT_EQ(1, bitmap_test(block_number));
    ASSERT_EQ(1U, mock_block_read_count);
}

static void test_cross_bitmap_block_free(void)
{
    u32 block_number;

    TEST("free uses a bit offset inside the second bitmap block");
    prepare_bitmap(TEST_TOTAL_BLOCKS, TEST_DATA_START, 2U, 0);

    /* 将第一个 bitmap 块填满，使下一次分配跨到第二个 bitmap 块。 */
    {
        u8 first[MINIRV_FS_BLOCK_SIZE];
        memset(first, 0xff, sizeof(first));
        mock_block_device_set_block(TEST_BITMAP_START, first);
        ASSERT_EQ(MINIRV_OK, buffer_cache_system_init());
    }

    ASSERT_EQ(MINIRV_OK, bitmap_alloc(&block_number));
    ASSERT_EQ(MINIRV_BITMAP_BITS_PER_BLOCK, block_number);
    ASSERT_EQ(MINIRV_OK, bitmap_free(block_number));
    ASSERT_EQ(0, bitmap_test(block_number));
    ASSERT_EQ(MINIRV_EINVAL, bitmap_free(block_number));
}

static void test_invalid_and_reserved_free(void)
{
    TEST("free rejects root, out-of-range and already-free blocks");
    prepare_bitmap(TEST_TOTAL_BLOCKS, TEST_DATA_START, 2U, 0);

    ASSERT_EQ(MINIRV_EINVAL, bitmap_free(TEST_DATA_START));
    ASSERT_EQ(MINIRV_EINVAL, bitmap_free(TEST_DATA_START - 1U));
    ASSERT_EQ(MINIRV_EINVAL, bitmap_free(TEST_TOTAL_BLOCKS));
    ASSERT_EQ(MINIRV_EINVAL, bitmap_free(TEST_DATA_START + 1U));
}

static void test_no_space(void)
{
    u32 block_number;

    TEST("full bitmap returns ENOSPC");
    prepare_bitmap(64U, TEST_DATA_START, 1U, 1);
    ASSERT_EQ(MINIRV_ENOSPC, bitmap_alloc(&block_number));
}

static void test_bitmap_only_flush(void)
{
    struct minirv_buffer *data_buffer;
    u32 block_number;

    TEST("bitmap flush writes bitmap blocks but not unrelated dirty data");
    prepare_bitmap(64U, TEST_DATA_START, 1U, 0);

    data_buffer = buffer_read(30U);
    ASSERT_TRUE(data_buffer != 0);
    data_buffer->data[0] ^= 0xffU;
    ASSERT_EQ(MINIRV_OK, buffer_mark_dirty(data_buffer));
    buffer_release(data_buffer);

    ASSERT_EQ(MINIRV_OK, bitmap_alloc(&block_number));
    ASSERT_EQ(MINIRV_OK, bitmap_flush());
    ASSERT_EQ(1U, mock_block_write_count);
    ASSERT_EQ(1, data_buffer->dirty);
}

static void test_busy_flush(void)
{
    struct minirv_buffer *bitmap_buffer;

    TEST("bitmap flush reports EBUSY for a held bitmap buffer");
    prepare_bitmap(64U, TEST_DATA_START, 1U, 0);

    bitmap_buffer = buffer_read(TEST_BITMAP_START);
    ASSERT_TRUE(bitmap_buffer != 0);
    bitmap_buffer->data[3] |= 1U;
    ASSERT_EQ(MINIRV_OK, buffer_mark_dirty(bitmap_buffer));
    ASSERT_EQ(MINIRV_EBUSY, bitmap_flush());
    buffer_release(bitmap_buffer);
}

int main(void)
{
    printf("=== Bitmap Tests ===\n\n");
    TEST_BEGIN();

    test_requires_initialization();
    test_absolute_block_allocation();
    test_cross_bitmap_block_free();
    test_invalid_and_reserved_free();
    test_no_space();
    test_bitmap_only_flush();
    test_busy_flush();

    TEST_END();
    return tests_failed == 0 ? 0 : 1;
}
