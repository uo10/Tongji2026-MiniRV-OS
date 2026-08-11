#include <stdio.h>
#include <string.h>

#include "../../kernel/include/api/io/console.h"
#include "../../kernel/include/base/error.h"
#include "../../kernel/io/buffer_cache/buffer_cache_internal.h"
#include "../../kernel/io/console/console_internal.h"
#include "../../kernel/io/filesystem/bitmap_internal.h"
#include "../../kernel/io/filesystem/file_internal.h"
#include "../../kernel/io/filesystem/inode_internal.h"
#include "../../kernel/io/filesystem/namespace_internal.h"
#include "../../kernel/io/uart/uart_internal.h"
#include "../../user/include/file.h"
#include "mocks/mock_block_device.h"
#include "mocks/mock_process.h"
#include "mocks/mock_superblock.h"
#include "mocks/mock_uart_mmio.h"
#include "mocks/mock_usercopy.h"
#include "test_utils.h"

#define TEST_INODE_START 2U
#define TEST_INODE_BLOCKS 4U
#define TEST_BITMAP_START 6U
#define TEST_DATA_START 7U
#define TEST_TOTAL_BLOCKS 128U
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

    per_block = MINIRV_FS_BLOCK_SIZE /
        (u32)sizeof(struct minirv_disk_inode);
    block_number = TEST_INODE_START + inode_number / per_block;
    offset = (usize)(inode_number % per_block) * sizeof(*inode);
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
    test_superblock.data_blocks = TEST_TOTAL_BLOCKS - TEST_DATA_START;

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
    for (block = TEST_INODE_START;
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

    mock_uart_reset();
    mock_process_reset();
    mock_usercopy_reset();
    test_uart_read = mock_uart_reg_read;
    test_uart_write = mock_uart_reg_write;
    uart_init_early();
    console_system_init();
    mock_uart_tx_count = 0U;

    ASSERT_EQ(MINIRV_OK, buffer_cache_system_init());
    ASSERT_EQ(MINIRV_OK, bitmap_init());
    ASSERT_EQ(MINIRV_OK, inode_system_init());
    ASSERT_EQ(MINIRV_OK, vfs_file_system_init());
}

static void get_root(struct minirv_inode **root)
{
    ASSERT_EQ(MINIRV_OK, inode_get(MINIRV_FS_ROOT_INODE, root));
}

static void test_regular_file_io(void)
{
    static const char payload[] = "hello-file";
    struct minirv_inode *root;
    struct vfs_file *created;
    struct vfs_file *first;
    struct vfs_file *second;
    struct vfs_file *kernel_file;
    struct minirv_file_stat file_status;
    char buffer[16];

    TEST("regular files provide offsets, stat and read_at");
    prepare_filesystem();
    get_root(&root);
    ASSERT_EQ(MINIRV_OK, namespace_create(root, "note", 4U, &created));
    ASSERT_EQ(
        (isize)(sizeof(payload) - 1U),
        vfs_file_write(created, payload, sizeof(payload) - 1U));
    ASSERT_EQ(MINIRV_OK, vfs_file_stat(created, &file_status));
    ASSERT_EQ(MINIRV_USER_FILE_REGULAR, file_status.type);
    ASSERT_EQ(sizeof(payload) - 1U, file_status.size);
    ASSERT_EQ(1, file_status.link_count);
    vfs_file_close(created);

    ASSERT_EQ(
        MINIRV_OK,
        namespace_open(root, "note", 4U, MINIRV_OPEN_READ, &first));
    ASSERT_EQ(
        MINIRV_OK,
        namespace_open(root, "note", 4U, MINIRV_OPEN_READ, &second));
    memset(buffer, 0, sizeof(buffer));
    ASSERT_EQ(2, vfs_file_read(first, buffer, 2U));
    ASSERT_MEM_EQ("he", buffer, 2U);
    ASSERT_EQ(5, vfs_file_read(second, buffer, 5U));
    ASSERT_MEM_EQ("hello", buffer, 5U);
    ASSERT_EQ(3, vfs_file_read(first, buffer, 3U));
    ASSERT_MEM_EQ("llo", buffer, 3U);
    ASSERT_EQ(MINIRV_EACCES, vfs_file_write(first, "x", 1U));

    ASSERT_EQ(MINIRV_OK, vfs_open_kernel("/note", &kernel_file));
    memset(buffer, 0, sizeof(buffer));
    ASSERT_EQ(4, vfs_read_at(kernel_file, buffer, 4U, 6U));
    ASSERT_MEM_EQ("file", buffer, 4U);
    ASSERT_EQ(1, vfs_file_read(kernel_file, buffer, 1U));
    ASSERT_EQ('h', buffer[0]);
    vfs_close_kernel(kernel_file);
    vfs_file_close(second);
    vfs_file_close(first);
    ASSERT_EQ(MINIRV_OK, inode_put(root));
}

static void test_create_truncates(void)
{
    struct minirv_inode *root;
    struct vfs_file *file;
    struct minirv_file_stat status;

    TEST("create truncates an existing regular file");
    prepare_filesystem();
    get_root(&root);
    ASSERT_EQ(MINIRV_OK, namespace_create(root, "item", 4U, &file));
    ASSERT_EQ(3, vfs_file_write(file, "abc", 3U));
    vfs_file_close(file);
    ASSERT_EQ(MINIRV_OK, namespace_create(root, "item", 4U, &file));
    ASSERT_EQ(MINIRV_OK, vfs_file_stat(file, &status));
    ASSERT_EQ(0, status.size);
    ASSERT_EQ(0, vfs_file_read(file, &status, 1U));
    vfs_file_close(file);
    ASSERT_EQ(MINIRV_OK, inode_put(root));
}

static void test_directories_and_unlink(void)
{
    struct minirv_inode *root;
    struct minirv_inode *directory;
    struct vfs_file *file;

    TEST("mkdir, relative paths and unlink enforce busy and empty rules");
    prepare_filesystem();
    get_root(&root);
    ASSERT_EQ(MINIRV_OK, namespace_mkdir(root, "dir", 3U));
    ASSERT_EQ(
        MINIRV_OK,
        namespace_resolve_directory(root, "dir", 3U, &directory));
    ASSERT_EQ(
        MINIRV_OK,
        namespace_create(directory, "child", 5U, &file));
    ASSERT_EQ(MINIRV_ENOTEMPTY, namespace_unlink(root, "dir", 3U));
    ASSERT_EQ(MINIRV_EBUSY, namespace_unlink(directory, "child", 5U));
    vfs_file_close(file);
    ASSERT_EQ(MINIRV_OK, namespace_unlink(directory, "child", 5U));
    ASSERT_EQ(MINIRV_EBUSY, namespace_unlink(root, "dir", 3U));
    ASSERT_EQ(MINIRV_OK, inode_put(directory));
    ASSERT_EQ(MINIRV_OK, namespace_unlink(root, "dir/", 4U));
    ASSERT_EQ(MINIRV_ENOENT, namespace_unlink(root, "dir", 3U));
    ASSERT_EQ(MINIRV_OK, inode_put(root));
}

static void test_pipe_lifecycle(void)
{
    struct vfs_file *reader;
    struct vfs_file *writer;
    struct vfs_file *duplicate;
    char buffer[8];

    TEST("pipes transfer data and report EOF and EPIPE");
    prepare_filesystem();
    ASSERT_EQ(MINIRV_OK, vfs_file_create_pipe(&reader, &writer));
    ASSERT_EQ(5, vfs_file_write(writer, "pipe!", 5U));
    ASSERT_EQ(5, vfs_file_read(reader, buffer, 5U));
    ASSERT_MEM_EQ("pipe!", buffer, 5U);
    ASSERT_EQ(MINIRV_OK, vfs_file_duplicate(reader));
    duplicate = reader;
    vfs_file_close(reader);
    vfs_file_close(writer);
    ASSERT_EQ(0, vfs_file_read(duplicate, buffer, sizeof(buffer)));
    vfs_file_close(duplicate);

    ASSERT_EQ(MINIRV_OK, vfs_file_create_pipe(&reader, &writer));
    vfs_file_close(reader);
    ASSERT_EQ(MINIRV_EPIPE, vfs_file_write(writer, "x", 1U));
    vfs_file_close(writer);
}

static void test_console_files(void)
{
    struct vfs_file *input;
    struct vfs_file *output;
    struct minirv_file_stat status;

    TEST("console objects enforce direction and expose stat type");
    prepare_filesystem();
    ASSERT_EQ(MINIRV_OK, vfs_file_get_console(1, &input));
    ASSERT_EQ(MINIRV_OK, vfs_file_get_console(0, &output));
    ASSERT_EQ(MINIRV_EACCES, vfs_file_write(input, "x", 1U));
    ASSERT_EQ(2, vfs_file_write(output, "ok", 2U));
    ASSERT_EQ(2, mock_uart_tx_count);
    ASSERT_MEM_EQ("ok", mock_uart_tx_buffer, 2U);
    ASSERT_EQ(MINIRV_OK, vfs_file_stat(output, &status));
    ASSERT_EQ(MINIRV_USER_FILE_CONSOLE, status.type);
    vfs_file_close(output);
    vfs_file_close(input);
}

static void test_file_table_exhaustion(void)
{
    struct minirv_inode *root;
    struct vfs_file *created;
    struct vfs_file *files[MINIRV_FILE_TABLE_COUNT];
    u32 count;
    i32 status;

    TEST("file table exhaustion returns ENFILE and recovers");
    prepare_filesystem();
    get_root(&root);
    ASSERT_EQ(MINIRV_OK, namespace_create(root, "many", 4U, &created));
    vfs_file_close(created);

    count = 0U;
    for (;;)
    {
        status = namespace_open(
            root, "many", 4U, MINIRV_OPEN_READ, &files[count]);
        if (status == MINIRV_ENFILE)
        {
            break;
        }
        ASSERT_EQ(MINIRV_OK, status);
        count++;
        ASSERT_TRUE(count < MINIRV_FILE_TABLE_COUNT);
    }
    ASSERT_EQ(MINIRV_FILE_TABLE_COUNT - 2U, count);
    while (count != 0U)
    {
        count--;
        vfs_file_close(files[count]);
    }
    ASSERT_EQ(
        MINIRV_OK,
        namespace_open(root, "many", 4U, MINIRV_OPEN_READ, &created));
    vfs_file_close(created);
    ASSERT_EQ(MINIRV_OK, inode_put(root));
}

static void test_invalid_inputs(void)
{
    struct minirv_inode *root;
    struct vfs_file *file;
    char long_path[MINIRV_MAX_PATH_LENGTH + 1U];

    TEST("file and namespace APIs reject invalid inputs");
    prepare_filesystem();
    get_root(&root);
    memset(long_path, 'x', sizeof(long_path));
    long_path[0] = '/';
    long_path[sizeof(long_path) - 1U] = '\0';
    ASSERT_EQ(
        MINIRV_EINVAL,
        namespace_open(root, "missing", 7U, 0, &file));
    ASSERT_EQ(
        MINIRV_ENOENT,
        namespace_open(root, "missing", 7U, MINIRV_OPEN_READ, &file));
    ASSERT_EQ(MINIRV_EINVAL, vfs_open_kernel("relative", &file));
    ASSERT_EQ(MINIRV_ENAMETOOLONG, vfs_open_kernel(long_path, &file));
    ASSERT_EQ(MINIRV_EINVAL, namespace_create(root, ".", 1U, &file));
    ASSERT_EQ(MINIRV_EINVAL, namespace_mkdir(root, ".", 1U));
    ASSERT_EQ(MINIRV_EINVAL, namespace_unlink(root, "..", 2U));
    ASSERT_EQ(MINIRV_OK, inode_put(root));
}

int main(void)
{
    printf("=== File Object Tests ===\n\n");
    TEST_BEGIN();

    test_regular_file_io();
    test_create_truncates();
    test_directories_and_unlink();
    test_pipe_lifecycle();
    test_console_files();
    test_file_table_exhaustion();
    test_invalid_inputs();

    TEST_END();
    return tests_failed == 0 ? 0 : 1;
}
