#include <stdio.h>
#include <string.h>

#include "../../kernel/include/base/error.h"
#include "../../kernel/io/buffer_cache/buffer_cache_internal.h"
#include "../../kernel/io/filesystem/bitmap_internal.h"
#include "../../kernel/io/filesystem/directory_internal.h"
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
    struct minirv_dir_entry root_entries[2];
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
    memset(root_entries, 0, sizeof(root_entries));

    root.type = MINIRV_INODE_DIRECTORY;
    root.link_count = 2U;
    root.size = sizeof(root_entries);
    root.blocks[0] = TEST_DATA_START;
    root_entries[0].inode_number = MINIRV_FS_ROOT_INODE;
    root_entries[0].name[0] = '.';
    root_entries[1].inode_number = MINIRV_FS_ROOT_INODE;
    root_entries[1].name[0] = '.';
    root_entries[1].name[1] = '.';

    mock_block_device_reset();
    for (
        block = TEST_INODE_START;
        block < TEST_INODE_START + TEST_INODE_BLOCKS;
        block++)
    {
        mock_block_device_set_block(block, zero_block);
    }
    memcpy(zero_block, root_entries, sizeof(root_entries));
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

static void get_root(struct minirv_inode **root)
{
    *root = 0;
    ASSERT_EQ(
        MINIRV_OK,
        inode_get(MINIRV_FS_ROOT_INODE, root));
}

static void allocate_inode(
    u16 type,
    struct minirv_inode **inode)
{
    *inode = 0;
    ASSERT_EQ(MINIRV_OK, inode_allocate(type, inode));
}

static void free_inode(struct minirv_inode *inode)
{
    ASSERT_EQ(MINIRV_OK, inode_lock(inode));
    ASSERT_EQ(MINIRV_OK, inode_free(inode));
    inode_unlock(inode);
    ASSERT_EQ(MINIRV_OK, inode_put(inode));
}

static void test_root_lookup(void)
{
    struct minirv_inode *root;
    struct minirv_inode *found;

    TEST("root dot entries can be looked up");
    prepare_filesystem();
    get_root(&root);

    ASSERT_EQ(MINIRV_OK, directory_lookup(root, ".", 1U, &found));
    ASSERT_TRUE(found == root);
    ASSERT_EQ(MINIRV_OK, inode_put(found));

    ASSERT_EQ(MINIRV_OK, directory_lookup(root, "..", 2U, &found));
    ASSERT_TRUE(found == root);
    ASSERT_EQ(MINIRV_OK, inode_put(found));

    ASSERT_EQ(
        MINIRV_ENOENT,
        directory_lookup(root, "missing", 7U, &found));
    ASSERT_EQ(MINIRV_OK, inode_put(root));
}

static void test_initialize_and_empty(void)
{
    struct minirv_inode *root;
    struct minirv_inode *child;
    struct minirv_inode *file;
    struct minirv_inode *found;
    struct minirv_inode *removed;
    i32 empty;

    TEST("new directory initializes dot entries without link changes");
    prepare_filesystem();
    get_root(&root);
    allocate_inode(MINIRV_INODE_DIRECTORY, &child);
    allocate_inode(MINIRV_INODE_FILE, &file);

    ASSERT_EQ(MINIRV_OK, directory_initialize(child, root));
    ASSERT_EQ(MINIRV_EEXIST, directory_initialize(child, root));
    ASSERT_EQ(0, child->link_count);
    ASSERT_EQ(2, root->link_count);

    ASSERT_EQ(MINIRV_OK, directory_lookup(child, ".", 1U, &found));
    ASSERT_TRUE(found == child);
    ASSERT_EQ(MINIRV_OK, inode_put(found));
    ASSERT_EQ(MINIRV_OK, directory_lookup(child, "..", 2U, &found));
    ASSERT_TRUE(found == root);
    ASSERT_EQ(MINIRV_OK, inode_put(found));
    ASSERT_EQ(MINIRV_OK, directory_is_empty(child, &empty));
    ASSERT_EQ(1, empty);

    ASSERT_EQ(MINIRV_OK, directory_insert(child, "file", 4U, file));
    ASSERT_EQ(0, file->link_count);
    ASSERT_EQ(0, child->link_count);
    ASSERT_EQ(2, root->link_count);
    ASSERT_EQ(MINIRV_OK, directory_is_empty(child, &empty));
    ASSERT_EQ(0, empty);
    ASSERT_EQ(MINIRV_OK, directory_remove(child, "file", 4U, &removed));
    ASSERT_TRUE(removed == file);
    ASSERT_EQ(0, removed->link_count);
    ASSERT_EQ(MINIRV_OK, inode_put(removed));
    ASSERT_EQ(MINIRV_OK, directory_is_empty(child, &empty));
    ASSERT_EQ(1, empty);

    free_inode(file);
    free_inode(child);
    ASSERT_EQ(MINIRV_OK, inode_put(root));
}

static void test_enumeration(void)
{
    struct directory_entry_info info;
    struct minirv_inode *root;
    struct minirv_inode *file;
    struct minirv_inode *child;

    TEST("enumeration skips dot entries and reports visible entries");
    prepare_filesystem();
    get_root(&root);
    allocate_inode(MINIRV_INODE_FILE, &file);
    allocate_inode(MINIRV_INODE_DIRECTORY, &child);
    ASSERT_EQ(0, directory_enumerate(root, 0U, &info));
    ASSERT_EQ(MINIRV_OK, directory_insert(root, "alpha", 5U, file));
    ASSERT_EQ(MINIRV_OK, directory_initialize(child, root));
    ASSERT_EQ(MINIRV_OK, directory_insert(root, "empty", 5U, child));

    memset(&info, 0, sizeof(info));
    ASSERT_EQ(1, directory_enumerate(root, 0U, &info));
    ASSERT_EQ(file->number, info.inode_number);
    ASSERT_EQ(5, info.name_length);
    ASSERT_MEM_EQ("alpha", info.name, 5U);
    memset(&info, 0, sizeof(info));
    ASSERT_EQ(1, directory_enumerate(root, 1U, &info));
    ASSERT_EQ(child->number, info.inode_number);
    ASSERT_EQ(5, info.name_length);
    ASSERT_MEM_EQ("empty", info.name, 5U);
    ASSERT_EQ(0, directory_enumerate(root, 2U, &info));
    ASSERT_EQ(0, directory_enumerate(child, 0U, &info));
    ASSERT_EQ(MINIRV_ENOTDIR, directory_enumerate(file, 0U, &info));
    ASSERT_EQ(MINIRV_EINVAL, directory_enumerate(root, 0U, 0));

    ASSERT_EQ(MINIRV_OK, inode_put(child));
    ASSERT_EQ(MINIRV_OK, inode_put(file));
    ASSERT_EQ(MINIRV_OK, inode_put(root));
}

static void test_insert_remove_and_hole_reuse(void)
{
    static const char maximum_name[MINIRV_FS_NAME_MAX] = {
        'a', 'b', 'c', 'd', 'e', 'f', 'g',
        'h', 'i', 'j', 'k', 'l', 'm', 'n',
        'o', 'p', 'q', 'r', 's', 't', 'u',
        'v', 'w', 'x', 'y', 'z', '0', '1'
    };
    struct minirv_inode *root;
    struct minirv_inode *first;
    struct minirv_inode *second;
    struct minirv_inode *found;
    struct minirv_inode *removed;
    struct minirv_dir_entry entry;
    u32 size_after_two;

    TEST("insert uses exact names and reuses removed slots");
    prepare_filesystem();
    get_root(&root);
    allocate_inode(MINIRV_INODE_FILE, &first);
    allocate_inode(MINIRV_INODE_FILE, &second);

    ASSERT_EQ(MINIRV_OK, directory_insert(root, "first", 5U, first));
    ASSERT_EQ(MINIRV_EEXIST, directory_insert(root, "first", 5U, second));
    ASSERT_EQ(MINIRV_OK, directory_insert(root, "second", 6U, second));
    ASSERT_EQ(MINIRV_OK, inode_lock(root));
    size_after_two = root->size;
    inode_unlock(root);

    ASSERT_EQ(MINIRV_OK, directory_lookup(root, "first", 5U, &found));
    ASSERT_TRUE(found == first);
    ASSERT_EQ(MINIRV_OK, inode_put(found));

    ASSERT_EQ(MINIRV_OK, directory_remove(root, "first", 5U, &removed));
    ASSERT_TRUE(removed == first);
    ASSERT_EQ(MINIRV_OK, inode_put(removed));
    ASSERT_EQ(
        MINIRV_OK,
        directory_insert(
            root,
            maximum_name,
            sizeof(maximum_name),
            first));

    ASSERT_EQ(MINIRV_OK, inode_lock(root));
    ASSERT_EQ(size_after_two, root->size);
    ASSERT_EQ(
        (isize)sizeof(entry),
        inode_read(
            root,
            &entry,
            sizeof(entry),
            2U * sizeof(entry)));
    inode_unlock(root);
    ASSERT_EQ(first->number, entry.inode_number);
    ASSERT_MEM_EQ(maximum_name, entry.name, sizeof(maximum_name));

    ASSERT_EQ(
        MINIRV_OK,
        directory_lookup(
            root,
            maximum_name,
            sizeof(maximum_name),
            &found));
    ASSERT_TRUE(found == first);
    ASSERT_EQ(MINIRV_OK, inode_put(found));

    ASSERT_EQ(
        MINIRV_OK,
        directory_remove(
            root,
            maximum_name,
            sizeof(maximum_name),
            &removed));
    ASSERT_EQ(MINIRV_OK, inode_put(removed));
    ASSERT_EQ(MINIRV_OK, directory_remove(root, "second", 6U, &removed));
    ASSERT_EQ(MINIRV_OK, inode_put(removed));

    free_inode(first);
    free_inode(second);
    ASSERT_EQ(MINIRV_OK, inode_put(root));
}

static void test_invalid_operations(void)
{
    struct minirv_inode *root;
    struct minirv_inode *file;
    struct minirv_inode *found;
    char embedded_zero[3];
    char too_long[MINIRV_FS_NAME_MAX + 1U];
    u32 original_size;

    TEST("invalid names and non-directory inodes are rejected");
    prepare_filesystem();
    get_root(&root);
    allocate_inode(MINIRV_INODE_FILE, &file);
    memset(too_long, 'x', sizeof(too_long));
    embedded_zero[0] = 'a';
    embedded_zero[1] = '\0';
    embedded_zero[2] = 'b';

    ASSERT_EQ(MINIRV_EINVAL, directory_insert(root, "", 0U, file));
    ASSERT_EQ(MINIRV_EINVAL, directory_insert(root, "a/b", 3U, file));
    ASSERT_EQ(
        MINIRV_EINVAL,
        directory_insert(root, embedded_zero, sizeof(embedded_zero), file));
    ASSERT_EQ(
        MINIRV_EINVAL,
        directory_insert(root, too_long, sizeof(too_long), file));
    ASSERT_EQ(MINIRV_EINVAL, directory_insert(root, ".", 1U, file));
    ASSERT_EQ(MINIRV_EINVAL, directory_insert(root, "..", 2U, file));
    ASSERT_EQ(MINIRV_EINVAL, directory_remove(root, ".", 1U, &found));
    ASSERT_EQ(MINIRV_EINVAL, directory_remove(root, "..", 2U, &found));
    ASSERT_EQ(MINIRV_ENOTDIR, directory_lookup(file, "x", 1U, &found));

    ASSERT_EQ(MINIRV_OK, inode_lock(root));
    original_size = root->size;
    root->size++;
    inode_unlock(root);
    ASSERT_EQ(MINIRV_EINVAL, directory_lookup(root, ".", 1U, &found));
    ASSERT_EQ(MINIRV_OK, inode_lock(root));
    root->size = original_size;
    inode_unlock(root);

    free_inode(file);
    ASSERT_EQ(MINIRV_OK, inode_put(root));
}

static void make_growth_name(u32 value, char name[5])
{
    name[0] = 'n';
    name[1] = (char)('a' + value % 26U);
    value /= 26U;
    name[2] = (char)('a' + value % 26U);
    value /= 26U;
    name[3] = (char)('a' + value % 26U);
    value /= 26U;
    name[4] = (char)('a' + value % 26U);
}

static void test_growth_into_indirect_block(void)
{
    struct minirv_inode *root;
    struct minirv_inode *file;
    struct minirv_inode *found;
    char name[5];
    u32 index;

    TEST("directory growth crosses into the indirect block");
    prepare_filesystem();
    get_root(&root);
    allocate_inode(MINIRV_INODE_FILE, &file);

    /*
     * 12 个直接块容纳 384 项；根目录已有两项，再插入 383 项后，
     * 最后一项位于第一个一级间接数据块。
     */
    for (index = 0U; index < 383U; index++)
    {
        make_growth_name(index, name);
        ASSERT_EQ(
            MINIRV_OK,
            directory_insert(root, name, sizeof(name), file));
    }

    ASSERT_EQ(MINIRV_OK, inode_lock(root));
    ASSERT_TRUE(
        root->blocks[MINIRV_FS_DIRECT_BLOCKS] != 0U);
    inode_unlock(root);

    make_growth_name(382U, name);
    ASSERT_EQ(
        MINIRV_OK,
        directory_lookup(root, name, sizeof(name), &found));
    ASSERT_TRUE(found == file);
    ASSERT_EQ(MINIRV_OK, inode_put(found));
    ASSERT_EQ(MINIRV_OK, inode_put(file));
    ASSERT_EQ(MINIRV_OK, inode_put(root));
}

static void test_corrupt_entry(void)
{
    struct minirv_inode *root;
    struct minirv_inode *found;
    struct minirv_dir_entry corrupt;

    TEST("corrupt directory entry is rejected");
    prepare_filesystem();
    get_root(&root);
    memset(&corrupt, 0, sizeof(corrupt));
    corrupt.inode_number = TEST_INODE_COUNT;
    corrupt.name[0] = 'x';

    ASSERT_EQ(MINIRV_OK, inode_lock(root));
    ASSERT_EQ(
        (isize)sizeof(corrupt),
        inode_write(root, &corrupt, sizeof(corrupt), root->size));
    inode_unlock(root);
    ASSERT_EQ(MINIRV_EINVAL, directory_lookup(root, "x", 1U, &found));
    ASSERT_EQ(MINIRV_OK, inode_put(root));
}

static void test_persistence(void)
{
    struct minirv_inode *root;
    struct minirv_inode *file;
    struct minirv_inode *reloaded_root;
    struct minirv_inode *found;
    u32 file_number;

    TEST("directory entry survives cache reinitialization");
    prepare_filesystem();
    get_root(&root);
    allocate_inode(MINIRV_INODE_FILE, &file);
    file_number = file->number;
    ASSERT_EQ(MINIRV_OK, directory_insert(root, "persist", 7U, file));
    ASSERT_EQ(MINIRV_OK, inode_put(root));
    ASSERT_EQ(MINIRV_OK, inode_put(file));
    ASSERT_EQ(MINIRV_OK, buffer_cache_flush());

    ASSERT_EQ(MINIRV_OK, buffer_cache_system_init());
    ASSERT_EQ(MINIRV_OK, bitmap_init());
    ASSERT_EQ(MINIRV_OK, inode_system_init());
    get_root(&reloaded_root);
    ASSERT_EQ(
        MINIRV_OK,
        directory_lookup(reloaded_root, "persist", 7U, &found));
    ASSERT_EQ(file_number, found->number);
    ASSERT_EQ(MINIRV_OK, inode_put(found));
    ASSERT_EQ(MINIRV_OK, inode_put(reloaded_root));
}

static void test_no_space(void)
{
    struct minirv_inode *root;
    struct minirv_inode *child;
    u8 full_bitmap[MINIRV_FS_BLOCK_SIZE];

    TEST("directory initialization propagates ENOSPC");
    prepare_filesystem();
    memset(full_bitmap, 0xff, sizeof(full_bitmap));
    mock_block_device_set_block(TEST_BITMAP_START, full_bitmap);
    ASSERT_EQ(MINIRV_OK, buffer_cache_system_init());
    ASSERT_EQ(MINIRV_OK, bitmap_init());
    ASSERT_EQ(MINIRV_OK, inode_system_init());

    get_root(&root);
    allocate_inode(MINIRV_INODE_DIRECTORY, &child);
    ASSERT_EQ(MINIRV_ENOSPC, directory_initialize(child, root));
    free_inode(child);
    ASSERT_EQ(MINIRV_OK, inode_put(root));
}

int main(void)
{
    printf("=== Directory Tests ===\n\n");
    TEST_BEGIN();

    test_root_lookup();
    test_initialize_and_empty();
    test_enumeration();
    test_insert_remove_and_hole_reuse();
    test_invalid_operations();
    test_growth_into_indirect_block();
    test_corrupt_entry();
    test_persistence();
    test_no_space();

    TEST_END();
    return tests_failed == 0 ? 0 : 1;
}
