#include <stdio.h>
#include <string.h>

#include "../../kernel/include/base/constants.h"
#include "../../kernel/include/base/error.h"
#include "../../kernel/io/buffer_cache/buffer_cache_internal.h"
#include "../../kernel/io/filesystem/bitmap_internal.h"
#include "../../kernel/io/filesystem/directory_internal.h"
#include "../../kernel/io/filesystem/inode_internal.h"
#include "../../kernel/io/filesystem/path_internal.h"
#include "mocks/mock_block_device.h"
#include "mocks/mock_superblock.h"
#include "test_utils.h"

#define TEST_INODE_START 2U
#define TEST_INODE_BLOCKS 4U
#define TEST_BITMAP_START 6U
#define TEST_DATA_START 7U
#define TEST_TOTAL_BLOCKS 96U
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

static void make_tree(
    struct minirv_inode **root,
    struct minirv_inode **alpha,
    struct minirv_inode **beta,
    struct minirv_inode **file)
{
    prepare_filesystem();
    ASSERT_EQ(
        MINIRV_OK,
        inode_get(MINIRV_FS_ROOT_INODE, root));
    ASSERT_EQ(
        MINIRV_OK,
        inode_allocate(MINIRV_INODE_DIRECTORY, alpha));
    ASSERT_EQ(
        MINIRV_OK,
        inode_allocate(MINIRV_INODE_DIRECTORY, beta));
    ASSERT_EQ(
        MINIRV_OK,
        inode_allocate(MINIRV_INODE_FILE, file));

    ASSERT_EQ(MINIRV_OK, directory_initialize(*alpha, *root));
    ASSERT_EQ(MINIRV_OK, directory_initialize(*beta, *alpha));
    ASSERT_EQ(MINIRV_OK, directory_insert(*root, "alpha", 5U, *alpha));
    ASSERT_EQ(MINIRV_OK, directory_insert(*alpha, "beta", 4U, *beta));
    ASSERT_EQ(MINIRV_OK, directory_insert(*beta, "file", 4U, *file));
}

static void release_tree(
    struct minirv_inode *root,
    struct minirv_inode *alpha,
    struct minirv_inode *beta,
    struct minirv_inode *file)
{
    ASSERT_EQ(MINIRV_OK, inode_put(file));
    ASSERT_EQ(MINIRV_OK, inode_put(beta));
    ASSERT_EQ(MINIRV_OK, inode_put(alpha));
    ASSERT_EQ(MINIRV_OK, inode_put(root));
}

static void test_absolute_and_relative_paths(void)
{
    struct minirv_inode *root;
    struct minirv_inode *alpha;
    struct minirv_inode *beta;
    struct minirv_inode *file;
    struct minirv_inode *found;
    static const char absolute[] = "/alpha/beta/file";
    static const char relative[] = "beta/file";
    static const char normalized[] =
        "/alpha//./beta/../beta/file";

    TEST("absolute, relative, dot and repeated slash paths resolve");
    make_tree(&root, &alpha, &beta, &file);

    ASSERT_EQ(
        MINIRV_OK,
        path_resolve(
            0,
            absolute,
            sizeof(absolute) - 1U,
            &found));
    ASSERT_TRUE(found == file);
    ASSERT_EQ(MINIRV_OK, inode_put(found));

    ASSERT_EQ(
        MINIRV_OK,
        path_resolve(
            alpha,
            relative,
            sizeof(relative) - 1U,
            &found));
    ASSERT_TRUE(found == file);
    ASSERT_EQ(MINIRV_OK, inode_put(found));

    ASSERT_EQ(
        MINIRV_OK,
        path_resolve(
            0,
            normalized,
            sizeof(normalized) - 1U,
            &found));
    ASSERT_TRUE(found == file);
    ASSERT_EQ(MINIRV_OK, inode_put(found));

    ASSERT_EQ(MINIRV_OK, path_resolve(0, "////", 4U, &found));
    ASSERT_TRUE(found == root);
    ASSERT_EQ(MINIRV_OK, inode_put(found));
    release_tree(root, alpha, beta, file);
}

static void test_trailing_slash(void)
{
    struct minirv_inode *root;
    struct minirv_inode *alpha;
    struct minirv_inode *beta;
    struct minirv_inode *file;
    struct minirv_inode *found;

    TEST("trailing slash requires a directory");
    make_tree(&root, &alpha, &beta, &file);

    ASSERT_EQ(
        MINIRV_OK,
        path_resolve(0, "/alpha/beta/", 12U, &found));
    ASSERT_TRUE(found == beta);
    ASSERT_EQ(MINIRV_OK, inode_put(found));
    ASSERT_EQ(
        MINIRV_ENOTDIR,
        path_resolve(0, "/alpha/beta/file/", 17U, &found));
    ASSERT_EQ(
        MINIRV_ENOTDIR,
        path_resolve(file, "./", 2U, &found));

    release_tree(root, alpha, beta, file);
}

static void test_parent_resolution(void)
{
    struct minirv_inode *root;
    struct minirv_inode *alpha;
    struct minirv_inode *beta;
    struct minirv_inode *file;
    struct minirv_inode *parent;
    char name[MINIRV_FS_NAME_MAX];
    usize name_length;
    i32 trailing_slash;
    usize index;

    TEST("parent resolution returns exact leaf and slash intent");
    make_tree(&root, &alpha, &beta, &file);

    memset(name, 'x', sizeof(name));
    ASSERT_EQ(
        MINIRV_OK,
        path_resolve_parent(
            0,
            "/alpha//beta/file/",
            18U,
            &parent,
            name,
            &name_length,
            &trailing_slash));
    ASSERT_TRUE(parent == beta);
    ASSERT_EQ(4U, name_length);
    ASSERT_EQ(1, trailing_slash);
    ASSERT_MEM_EQ("file", name, 4U);
    for (index = 4U; index < sizeof(name); index++)
    {
        ASSERT_EQ(0, name[index]);
    }
    ASSERT_EQ(MINIRV_OK, inode_put(parent));

    ASSERT_EQ(
        MINIRV_OK,
        path_resolve_parent(
            beta,
            "file",
            4U,
            &parent,
            name,
            &name_length,
            &trailing_slash));
    ASSERT_TRUE(parent == beta);
    ASSERT_EQ(4U, name_length);
    ASSERT_EQ(0, trailing_slash);
    ASSERT_EQ(MINIRV_OK, inode_put(parent));

    ASSERT_EQ(
        MINIRV_OK,
        path_resolve_parent(
            alpha,
            "beta/..",
            7U,
            &parent,
            name,
            &name_length,
            &trailing_slash));
    ASSERT_TRUE(parent == beta);
    ASSERT_EQ(2U, name_length);
    ASSERT_MEM_EQ("..", name, 2U);
    ASSERT_EQ(MINIRV_OK, inode_put(parent));

    ASSERT_EQ(
        MINIRV_EINVAL,
        path_resolve_parent(
            0,
            "/",
            1U,
            &parent,
            name,
            &name_length,
            &trailing_slash));

    release_tree(root, alpha, beta, file);
}

static void test_invalid_and_missing_paths(void)
{
    struct minirv_inode *root;
    struct minirv_inode *alpha;
    struct minirv_inode *beta;
    struct minirv_inode *file;
    struct minirv_inode *found;
    char embedded_zero[3];
    char long_component[MINIRV_FS_NAME_MAX + 1U];
    char too_long[MINIRV_MAX_PATH_LENGTH];

    TEST("invalid, missing and non-directory paths fail");
    make_tree(&root, &alpha, &beta, &file);
    embedded_zero[0] = 'a';
    embedded_zero[1] = '\0';
    embedded_zero[2] = 'b';
    memset(long_component, 'x', sizeof(long_component));
    memset(too_long, '.', sizeof(too_long));

    ASSERT_EQ(MINIRV_EINVAL, path_resolve(root, "", 0U, &found));
    ASSERT_EQ(MINIRV_EINVAL, path_resolve(root, 0, 1U, &found));
    ASSERT_EQ(
        MINIRV_EINVAL,
        path_resolve(root, embedded_zero, sizeof(embedded_zero), &found));
    ASSERT_EQ(
        MINIRV_ENAMETOOLONG,
        path_resolve(root, long_component, sizeof(long_component), &found));
    ASSERT_EQ(
        MINIRV_ENAMETOOLONG,
        path_resolve(root, too_long, sizeof(too_long), &found));
    ASSERT_EQ(MINIRV_EINVAL, path_resolve(0, "alpha", 5U, &found));
    ASSERT_EQ(
        MINIRV_ENOENT,
        path_resolve(0, "/alpha/missing", 14U, &found));
    ASSERT_EQ(
        MINIRV_ENOTDIR,
        path_resolve(0, "/alpha/beta/file/child", 22U, &found));

    release_tree(root, alpha, beta, file);
}

static void test_length_limit_and_references(void)
{
    struct minirv_inode *root;
    struct minirv_inode *alpha;
    struct minirv_inode *beta;
    struct minirv_inode *file;
    struct minirv_inode *found;
    char maximum_path[MINIRV_MAX_PATH_LENGTH - 1U];
    usize index;
    u32 alpha_references;
    u32 root_references;

    TEST("127-byte paths work and traversal balances references");
    make_tree(&root, &alpha, &beta, &file);
    for (index = 0U; index + 1U < sizeof(maximum_path); index += 2U)
    {
        maximum_path[index] = '.';
        maximum_path[index + 1U] = '/';
    }
    maximum_path[sizeof(maximum_path) - 1U] = '.';

    alpha_references = alpha->reference_count;
    root_references = root->reference_count;
    ASSERT_EQ(
        MINIRV_OK,
        path_resolve(
            alpha,
            maximum_path,
            sizeof(maximum_path),
            &found));
    ASSERT_TRUE(found == alpha);
    ASSERT_EQ(MINIRV_OK, inode_put(found));
    ASSERT_EQ(alpha_references, alpha->reference_count);

    ASSERT_EQ(
        MINIRV_ENOENT,
        path_resolve(alpha, "missing", 7U, &found));
    ASSERT_EQ(alpha_references, alpha->reference_count);

    ASSERT_EQ(
        MINIRV_OK,
        path_resolve(alpha, "/", 1U, &found));
    ASSERT_TRUE(found == root);
    ASSERT_EQ(MINIRV_OK, inode_put(found));
    ASSERT_EQ(alpha_references, alpha->reference_count);
    ASSERT_EQ(root_references, root->reference_count);

    release_tree(root, alpha, beta, file);
}

static void test_persistence(void)
{
    struct minirv_inode *root;
    struct minirv_inode *alpha;
    struct minirv_inode *beta;
    struct minirv_inode *file;
    struct minirv_inode *found;
    u32 file_number;

    TEST("path lookup survives cache reinitialization");
    make_tree(&root, &alpha, &beta, &file);
    file_number = file->number;
    release_tree(root, alpha, beta, file);
    ASSERT_EQ(MINIRV_OK, buffer_cache_flush());

    ASSERT_EQ(MINIRV_OK, buffer_cache_system_init());
    ASSERT_EQ(MINIRV_OK, bitmap_init());
    ASSERT_EQ(MINIRV_OK, inode_system_init());
    ASSERT_EQ(
        MINIRV_OK,
        path_resolve(0, "/alpha/beta/file", 16U, &found));
    ASSERT_EQ(file_number, found->number);
    ASSERT_EQ(MINIRV_OK, inode_put(found));
}

int main(void)
{
    printf("=== Path Tests ===\n\n");
    TEST_BEGIN();

    test_absolute_and_relative_paths();
    test_trailing_slash();
    test_parent_resolution();
    test_invalid_and_missing_paths();
    test_length_limit_and_references();
    test_persistence();

    TEST_END();
    return tests_failed == 0 ? 0 : 1;
}
