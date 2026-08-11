#include <stdio.h>
#include <string.h>

#include "../../kernel/include/base/error.h"
#include "../../kernel/io/buffer_cache/buffer_cache_internal.h"
#include "../../kernel/io/filesystem/bitmap_internal.h"
#include "../../kernel/io/filesystem/inode_internal.h"
#include "mocks/mock_block_device.h"
#include "mocks/mock_superblock.h"
#include "test_utils.h"

#define TEST_INODE_START 2U
#define TEST_INODE_BLOCKS 4U
#define TEST_BITMAP_START 6U
#define TEST_DATA_START 7U
#define TEST_TOTAL_BLOCKS 64U
#define TEST_INODE_COUNT 64U

static struct minirv_superblock test_superblock;

static void set_bitmap_bit(u8 *bitmap, u32 block_number)
{
    bitmap[block_number / 8U] |=
        (u8)(1U << (block_number % 8U));
}

static void write_test_inode(
    u32 inode_number,
    const struct minirv_disk_inode *inode)
{
    u8 block[MINIRV_FS_BLOCK_SIZE];
    u32 per_block;
    u32 block_number;
    usize offset;

    per_block =
        MINIRV_FS_BLOCK_SIZE /
        (u32)sizeof(struct minirv_disk_inode);
    block_number =
        TEST_INODE_START + inode_number / per_block;
    offset =
        (usize)(inode_number % per_block) *
        sizeof(struct minirv_disk_inode);

    mock_block_device_get_block(block_number, block);
    memcpy(block + offset, inode, sizeof(*inode));
    mock_block_device_set_block(block_number, block);
}

static void prepare_filesystem(void)
{
    struct minirv_disk_inode root;
    u8 zero_block[MINIRV_FS_BLOCK_SIZE];
    u8 bitmap[MINIRV_FS_BLOCK_SIZE];
    u32 block;

    memset(&test_superblock, 0, sizeof(test_superblock));
    test_superblock.magic = MINIRV_FS_MAGIC;
    test_superblock.format_version = MINIRV_FS_FORMAT_VERSION;
    test_superblock.total_blocks = TEST_TOTAL_BLOCKS;
    test_superblock.block_size = MINIRV_FS_BLOCK_SIZE;
    test_superblock.inode_count = TEST_INODE_COUNT;
    test_superblock.inode_start = TEST_INODE_START;
    test_superblock.inode_blocks = TEST_INODE_BLOCKS;
    test_superblock.bitmap_start = TEST_BITMAP_START;
    test_superblock.bitmap_blocks = 1U;
    test_superblock.data_start = TEST_DATA_START;
    test_superblock.data_blocks =
        TEST_TOTAL_BLOCKS - TEST_DATA_START;

    memset(zero_block, 0, sizeof(zero_block));
    memset(bitmap, 0, sizeof(bitmap));
    memset(&root, 0, sizeof(root));
    root.type = MINIRV_INODE_DIRECTORY;
    root.link_count = 2U;
    root.blocks[0] = TEST_DATA_START;

    mock_block_device_reset();
    for (
        block = TEST_INODE_START;
        block < TEST_INODE_START + TEST_INODE_BLOCKS;
        block++)
    {
        mock_block_device_set_block(block, zero_block);
    }
    mock_block_device_set_block(TEST_DATA_START, zero_block);

    for (block = 0U; block <= TEST_DATA_START; block++)
    {
        set_bitmap_bit(bitmap, block);
    }
    mock_block_device_set_block(TEST_BITMAP_START, bitmap);
    write_test_inode(MINIRV_FS_ROOT_INODE, &root);
    mock_superblock_set(&test_superblock);

    ASSERT_EQ(MINIRV_OK, buffer_cache_system_init());
    ASSERT_EQ(MINIRV_OK, bitmap_init());
    ASSERT_EQ(MINIRV_OK, inode_system_init());
}

static void test_root_and_cache_references(void)
{
    struct minirv_inode *first;
    struct minirv_inode *second;

    TEST("root inode loads and cache returns one object");
    prepare_filesystem();

    ASSERT_EQ(MINIRV_OK, inode_get(MINIRV_FS_ROOT_INODE, &first));
    ASSERT_EQ(MINIRV_OK, inode_get(MINIRV_FS_ROOT_INODE, &second));
    ASSERT_TRUE(first == second);
    ASSERT_EQ(2U, first->reference_count);
    ASSERT_EQ(MINIRV_OK, inode_lock(first));
    ASSERT_EQ(MINIRV_INODE_DIRECTORY, first->type);
    ASSERT_EQ(2, first->link_count);
    inode_unlock(first);
    ASSERT_EQ(MINIRV_OK, inode_put(first));
    ASSERT_EQ(MINIRV_OK, inode_put(second));
    ASSERT_EQ(MINIRV_EINVAL, inode_put(second));
}

static void test_allocation_and_reuse(void)
{
    struct minirv_inode *inode;
    struct minirv_inode *reused;
    u32 inode_number;

    TEST("free inode is allocated, reclaimed and reused");
    prepare_filesystem();

    ASSERT_EQ(
        MINIRV_OK,
        inode_allocate(MINIRV_INODE_FILE, &inode));
    inode_number = inode->number;
    ASSERT_EQ(2U, inode_number);
    ASSERT_EQ(MINIRV_OK, inode_lock(inode));
    ASSERT_EQ(MINIRV_INODE_FILE, inode->type);
    ASSERT_EQ(MINIRV_OK, inode_free(inode));
    inode_unlock(inode);
    ASSERT_EQ(MINIRV_OK, inode_put(inode));

    ASSERT_EQ(
        MINIRV_OK,
        inode_allocate(MINIRV_INODE_DIRECTORY, &reused));
    ASSERT_EQ(inode_number, reused->number);
    ASSERT_EQ(MINIRV_OK, inode_lock(reused));
    ASSERT_EQ(MINIRV_INODE_DIRECTORY, reused->type);
    inode_unlock(reused);
    ASSERT_EQ(MINIRV_OK, inode_put(reused));
}

static void test_direct_indirect_and_persistence(void)
{
    static u8 source[
        MINIRV_FS_DIRECT_BLOCKS * MINIRV_FS_BLOCK_SIZE + 37U];
    static u8 destination[sizeof(source)];
    struct minirv_inode *inode;
    struct minirv_inode *reloaded;
    u32 inode_number;
    u32 direct_block;
    u32 indirect_block;
    u32 indirect_data_block;
    struct minirv_buffer *buffer;
    u32 *entries;
    usize index;

    TEST("read/write crosses direct-indirect boundary and persists");
    prepare_filesystem();
    for (index = 0U; index < sizeof(source); index++)
    {
        source[index] = (u8)(index * 17U + 3U);
    }
    memset(destination, 0, sizeof(destination));

    ASSERT_EQ(
        MINIRV_OK,
        inode_allocate(MINIRV_INODE_FILE, &inode));
    inode_number = inode->number;
    ASSERT_EQ(MINIRV_OK, inode_lock(inode));
    ASSERT_EQ(
        (isize)sizeof(source),
        inode_write(inode, source, sizeof(source), 0U));
    ASSERT_EQ((u32)sizeof(source), inode->size);
    ASSERT_TRUE(inode->blocks[0] > TEST_DATA_START);
    ASSERT_TRUE(
        inode->blocks[MINIRV_FS_DIRECT_BLOCKS] >
        TEST_DATA_START);
    direct_block = inode->blocks[0];
    indirect_block = inode->blocks[MINIRV_FS_DIRECT_BLOCKS];

    buffer = buffer_read(indirect_block);
    ASSERT_TRUE(buffer != 0);
    entries = (u32 *)buffer->data;
    indirect_data_block = entries[0];
    ASSERT_TRUE(indirect_data_block > TEST_DATA_START);
    buffer_release(buffer);

    ASSERT_EQ(
        (isize)sizeof(destination),
        inode_read(inode, destination, sizeof(destination), 0U));
    ASSERT_MEM_EQ(source, destination, sizeof(source));
    inode_unlock(inode);
    ASSERT_EQ(MINIRV_OK, inode_put(inode));
    ASSERT_EQ(MINIRV_OK, buffer_cache_flush());

    ASSERT_EQ(MINIRV_OK, buffer_cache_system_init());
    ASSERT_EQ(MINIRV_OK, bitmap_init());
    ASSERT_EQ(MINIRV_OK, inode_system_init());
    ASSERT_EQ(MINIRV_OK, inode_get(inode_number, &reloaded));
    ASSERT_EQ(MINIRV_OK, inode_lock(reloaded));
    memset(destination, 0, sizeof(destination));
    ASSERT_EQ(
        (isize)sizeof(destination),
        inode_read(reloaded, destination, sizeof(destination), 0U));
    ASSERT_MEM_EQ(source, destination, sizeof(source));

    ASSERT_EQ(MINIRV_OK, inode_truncate(reloaded));
    ASSERT_EQ(0U, reloaded->size);
    ASSERT_EQ(0U, reloaded->blocks[0]);
    ASSERT_EQ(
        0U,
        reloaded->blocks[MINIRV_FS_DIRECT_BLOCKS]);
    ASSERT_EQ(0, bitmap_test(direct_block));
    ASSERT_EQ(0, bitmap_test(indirect_block));
    ASSERT_EQ(0, bitmap_test(indirect_data_block));
    inode_unlock(reloaded);
    ASSERT_EQ(MINIRV_OK, inode_put(reloaded));
}

static void test_bounds_and_cache_exhaustion(void)
{
    struct minirv_inode *held[MINIRV_INODE_CACHE_COUNT];
    struct minirv_inode *extra;
    struct minirv_inode *inode;
    u8 byte;
    u32 index;

    TEST("inode bounds and cache exhaustion return errors");
    prepare_filesystem();
    ASSERT_EQ(MINIRV_EINVAL, inode_get(0U, &extra));
    ASSERT_EQ(
        MINIRV_EINVAL,
        inode_get(TEST_INODE_COUNT, &extra));

    for (index = 0U; index < MINIRV_INODE_CACHE_COUNT; index++)
    {
        ASSERT_EQ(MINIRV_OK, inode_get(index + 1U, &held[index]));
    }
    ASSERT_EQ(
        MINIRV_ENOMEM,
        inode_get(MINIRV_INODE_CACHE_COUNT + 1U, &extra));
    for (index = 0U; index < MINIRV_INODE_CACHE_COUNT; index++)
    {
        ASSERT_EQ(MINIRV_OK, inode_put(held[index]));
    }

    ASSERT_EQ(
        MINIRV_OK,
        inode_allocate(MINIRV_INODE_FILE, &inode));
    ASSERT_EQ(MINIRV_OK, inode_lock(inode));
    byte = 0x5aU;
    ASSERT_EQ(
        MINIRV_EINVAL,
        inode_write(inode, &byte, 1U, 1U));
    ASSERT_EQ(
        MINIRV_ENOSPC,
        inode_write(
            inode,
            &byte,
            (usize)MINIRV_FS_MAX_FILE_SIZE + 1U,
            0U));
    ASSERT_EQ(0, inode_read(inode, &byte, 1U, 0U));
    inode_unlock(inode);
    ASSERT_EQ(MINIRV_OK, inode_put(inode));
}

static void test_reference_and_dirty_guards(void)
{
    struct minirv_inode *inode;

    TEST("final put rejects unsynchronized inode metadata");
    prepare_filesystem();
    ASSERT_EQ(
        MINIRV_OK,
        inode_allocate(MINIRV_INODE_FILE, &inode));
    ASSERT_EQ(MINIRV_OK, inode_lock(inode));
    inode->link_count = 1U;
    inode->metadata_dirty = 1;
    inode_unlock(inode);
    ASSERT_EQ(MINIRV_EBUSY, inode_put(inode));
    ASSERT_EQ(MINIRV_OK, inode_lock(inode));
    ASSERT_EQ(MINIRV_OK, inode_sync(inode));
    inode_unlock(inode);
    ASSERT_EQ(MINIRV_OK, inode_put(inode));

    TEST("inode reclaim requires the final reference");
    prepare_filesystem();
    ASSERT_EQ(
        MINIRV_OK,
        inode_allocate(MINIRV_INODE_FILE, &inode));
    ASSERT_EQ(MINIRV_OK, inode_duplicate(inode));
    ASSERT_EQ(MINIRV_OK, inode_lock(inode));
    ASSERT_EQ(MINIRV_EBUSY, inode_free(inode));
    inode_unlock(inode);
    ASSERT_EQ(MINIRV_OK, inode_put(inode));
    ASSERT_EQ(MINIRV_OK, inode_lock(inode));
    ASSERT_EQ(MINIRV_OK, inode_free(inode));
    inode_unlock(inode);
    ASSERT_EQ(MINIRV_OK, inode_put(inode));
}

static void test_corrupt_block_pointer(void)
{
    struct minirv_disk_inode disk_inode;
    struct minirv_inode *inode;

    TEST("inode load rejects metadata block as file data");
    prepare_filesystem();
    memset(&disk_inode, 0, sizeof(disk_inode));
    disk_inode.type = MINIRV_INODE_FILE;
    disk_inode.blocks[0] = TEST_BITMAP_START;
    write_test_inode(2U, &disk_inode);

    ASSERT_EQ(MINIRV_OK, inode_get(2U, &inode));
    ASSERT_EQ(MINIRV_EINVAL, inode_lock(inode));
    ASSERT_EQ(MINIRV_OK, inode_put(inode));
}

static void test_late_init_validates_root(void)
{
    struct minirv_disk_inode corrupt_root;

    TEST("filesystem late init validates the root inode");
    prepare_filesystem();
    ASSERT_EQ(MINIRV_OK, filesystem_init_late());

    TEST("filesystem late init rejects a corrupt root inode");
    prepare_filesystem();
    memset(&corrupt_root, 0, sizeof(corrupt_root));
    corrupt_root.type = 99U;
    write_test_inode(MINIRV_FS_ROOT_INODE, &corrupt_root);
    ASSERT_EQ(MINIRV_EINVAL, filesystem_init_late());
}

static void test_disk_space_exhaustion(void)
{
    struct minirv_inode *inode;
    u8 full_bitmap[MINIRV_FS_BLOCK_SIZE];
    u8 byte;

    TEST("data allocation reports ENOSPC without growing inode");
    prepare_filesystem();
    memset(full_bitmap, 0xff, sizeof(full_bitmap));
    mock_block_device_set_block(TEST_BITMAP_START, full_bitmap);
    ASSERT_EQ(MINIRV_OK, buffer_cache_system_init());
    ASSERT_EQ(MINIRV_OK, bitmap_init());
    ASSERT_EQ(MINIRV_OK, inode_system_init());

    ASSERT_EQ(
        MINIRV_OK,
        inode_allocate(MINIRV_INODE_FILE, &inode));
    ASSERT_EQ(MINIRV_OK, inode_lock(inode));
    byte = 0x33U;
    ASSERT_EQ(MINIRV_ENOSPC, inode_write(inode, &byte, 1U, 0U));
    ASSERT_EQ(0U, inode->size);
    ASSERT_EQ(0U, inode->blocks[0]);
    inode_unlock(inode);
    ASSERT_EQ(MINIRV_OK, inode_put(inode));
}

int main(void)
{
    printf("=== Inode Tests ===\n\n");
    TEST_BEGIN();

    test_root_and_cache_references();
    test_allocation_and_reuse();
    test_direct_indirect_and_persistence();
    test_bounds_and_cache_exhaustion();
    test_reference_and_dirty_guards();
    test_corrupt_block_pointer();
    test_late_init_validates_root();
    test_disk_space_exhaustion();

    TEST_END();
    return tests_failed == 0 ? 0 : 1;
}
