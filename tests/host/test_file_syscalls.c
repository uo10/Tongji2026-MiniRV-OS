#include <stdio.h>
#include <string.h>

#include "../../kernel/include/api/io/console.h"
#include "../../kernel/include/api/io/file_syscalls.h"
#include "../../kernel/include/api/io/process_io.h"
#include "../../kernel/include/base/error.h"
#include "../../kernel/io/buffer_cache/buffer_cache_internal.h"
#include "../../kernel/io/console/console_internal.h"
#include "../../kernel/io/filesystem/bitmap_internal.h"
#include "../../kernel/io/filesystem/fs_format.h"
#include "../../kernel/io/filesystem/inode_internal.h"
#include "../../kernel/io/uart/uart_internal.h"
#include "../../user/include/file.h"
#include "../../user/include/syscall_ids.h"
#include "mocks/mock_block_device.h"
#include "mocks/mock_memory.h"
#include "mocks/mock_process.h"
#include "mocks/mock_superblock.h"
#include "mocks/mock_syscall.h"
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
static struct process_io *test_io;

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
    mock_memory_reset();
    mock_usercopy_reset();
    mock_syscall_reset();
    test_uart_read = mock_uart_reg_read;
    test_uart_write = mock_uart_reg_write;
    uart_init_early();
    console_system_init();

    ASSERT_EQ(MINIRV_OK, buffer_cache_system_init());
    ASSERT_EQ(MINIRV_OK, bitmap_init());
    ASSERT_EQ(MINIRV_OK, inode_system_init());
    ASSERT_EQ(MINIRV_OK, file_syscalls_register());
    test_io = process_io_create();
    ASSERT_TRUE(test_io != 0);
    mock_process_set_io(test_io);
}

static void finish_filesystem(void)
{
    mock_process_set_io(0);
    process_io_destroy(test_io);
    test_io = 0;
    ASSERT_EQ(0, mock_memory_allocated_pages);
}

static i64 invoke_path(u32 identifier, const char *path)
{
    mock_syscall_set_address(0, (vaddr_t)path);
    return mock_syscall_invoke(identifier);
}

static i64 invoke_close(file_descriptor_t descriptor)
{
    mock_syscall_set_i32(0, descriptor);
    return mock_syscall_invoke(MINIRV_SYS_CLOSE);
}

static i64 invoke_transfer(
    u32 identifier,
    file_descriptor_t descriptor,
    void *buffer,
    i32 length)
{
    mock_syscall_set_i32(0, descriptor);
    mock_syscall_set_address(1, (vaddr_t)buffer);
    mock_syscall_set_i32(2, length);
    return mock_syscall_invoke(identifier);
}

static i64 invoke_readdir(
    const char *path,
    i32 index,
    struct minirv_directory_entry *entry)
{
    mock_syscall_set_address(0, (vaddr_t)path);
    mock_syscall_set_i32(1, index);
    mock_syscall_set_address(2, (vaddr_t)entry);
    return mock_syscall_invoke(MINIRV_SYS_READDIR);
}

static void test_registration(void)
{
    u32 identifier;

    TEST("registers all file syscall handlers without changing old IDs");
    prepare_filesystem();
    for (identifier = MINIRV_SYS_READ;
         identifier <= MINIRV_SYS_FSTAT;
         identifier++)
    {
        ASSERT_TRUE(mock_syscall_is_registered(identifier));
    }
    ASSERT_TRUE(mock_syscall_is_registered(MINIRV_SYS_READDIR));
    finish_filesystem();

    mock_syscall_reset();
    mock_syscall_registration_failure_id = MINIRV_SYS_MKDIR;
    mock_syscall_registration_failure_status = MINIRV_EBUSY;
    ASSERT_EQ(MINIRV_EBUSY, file_syscalls_register());
}

static void test_readdir(void)
{
    struct minirv_directory_entry entry;
    file_descriptor_t file;

    TEST("readdir handles root, cwd, empty, types, bounds and errors");
    prepare_filesystem();
    memset(&entry, 0xff, sizeof(entry));
    ASSERT_EQ(0, invoke_readdir("/", 0, &entry));
    ASSERT_EQ(MINIRV_OK, invoke_path(MINIRV_SYS_MKDIR, "/demo"));
    file = (file_descriptor_t)invoke_path(
        MINIRV_SYS_CREATE, "/demo/a.txt");
    ASSERT_EQ(3, file);
    ASSERT_EQ(MINIRV_OK, invoke_close(file));

    memset(&entry, 0xff, sizeof(entry));
    ASSERT_EQ(1, invoke_readdir("/", 0, &entry));
    ASSERT_EQ(MINIRV_USER_FILE_DIRECTORY, entry.type);
    ASSERT_EQ(4, entry.name_length);
    ASSERT_TRUE(strcmp(entry.name, "demo") == 0);
    ASSERT_EQ(0, invoke_readdir("/", 1, &entry));

    memset(&entry, 0xff, sizeof(entry));
    ASSERT_EQ(1, invoke_readdir("/demo", 0, &entry));
    ASSERT_EQ(MINIRV_USER_FILE_REGULAR, entry.type);
    ASSERT_EQ(5, entry.name_length);
    ASSERT_TRUE(strcmp(entry.name, "a.txt") == 0);
    ASSERT_EQ(0, invoke_readdir("/demo", 1, &entry));
    ASSERT_EQ(MINIRV_OK, invoke_path(MINIRV_SYS_CHDIR, "/demo"));
    ASSERT_EQ(1, invoke_readdir(".", 0, &entry));
    ASSERT_TRUE(strcmp(entry.name, "a.txt") == 0);

    ASSERT_EQ(MINIRV_ENOTDIR, invoke_readdir("a.txt", 0, &entry));
    ASSERT_EQ(MINIRV_ENOENT, invoke_readdir("missing", 0, &entry));
    ASSERT_EQ(MINIRV_EINVAL, invoke_readdir(".", -1, &entry));
    mock_copy_to_user_mode = MINIRV_EFAULT;
    ASSERT_EQ(MINIRV_EFAULT, invoke_readdir(".", 0, &entry));
    mock_copy_to_user_mode = 0;
    finish_filesystem();
}

static void test_regular_file_lifecycle(void)
{
    char payload[600];
    char result[600];
    struct minirv_file_stat status;
    file_descriptor_t descriptor;
    file_descriptor_t duplicate;
    usize index;

    TEST("create, write, stat, dup, open, read, close and unlink compose");
    prepare_filesystem();
    for (index = 0U; index < sizeof(payload); index++)
    {
        payload[index] = (char)('a' + index % 26U);
    }
    descriptor = (file_descriptor_t)invoke_path(MINIRV_SYS_CREATE, "/work");
    ASSERT_EQ(3, descriptor);
    ASSERT_EQ(
        sizeof(payload),
        invoke_transfer(MINIRV_SYS_WRITE, descriptor,
                        payload, sizeof(payload)));

    memset(&status, 0xff, sizeof(status));
    mock_syscall_set_i32(0, descriptor);
    mock_syscall_set_address(1, (vaddr_t)&status);
    ASSERT_EQ(MINIRV_OK, mock_syscall_invoke(MINIRV_SYS_FSTAT));
    ASSERT_EQ(MINIRV_USER_FILE_REGULAR, status.type);
    ASSERT_EQ(sizeof(payload), status.size);
    ASSERT_EQ(0, status.reserved);

    mock_syscall_set_i32(0, descriptor);
    duplicate = (file_descriptor_t)mock_syscall_invoke(MINIRV_SYS_DUP);
    ASSERT_EQ(4, duplicate);
    ASSERT_EQ(MINIRV_OK, invoke_close(duplicate));
    ASSERT_EQ(MINIRV_OK, invoke_close(descriptor));

    mock_syscall_set_address(0, (vaddr_t)"/work");
    mock_syscall_set_i32(1, MINIRV_OPEN_READ);
    descriptor = (file_descriptor_t)mock_syscall_invoke(MINIRV_SYS_OPEN);
    ASSERT_EQ(3, descriptor);
    memset(result, 0, sizeof(result));
    ASSERT_EQ(
        sizeof(result),
        invoke_transfer(MINIRV_SYS_READ, descriptor,
                        result, sizeof(result)));
    ASSERT_MEM_EQ(payload, result, sizeof(payload));
    ASSERT_EQ(0, invoke_transfer(
        MINIRV_SYS_READ, descriptor, result, sizeof(result)));
    ASSERT_EQ(MINIRV_OK, invoke_close(descriptor));
    ASSERT_EQ(MINIRV_OK, invoke_path(MINIRV_SYS_UNLINK, "/work"));
    finish_filesystem();
}

static void test_directory_and_pipe(void)
{
    file_descriptor_t file;
    file_descriptor_t descriptors[2];
    char result[5];

    TEST("mkdir, chdir, cwd protection, relative paths and pipe compose");
    prepare_filesystem();
    ASSERT_EQ(MINIRV_OK, invoke_path(MINIRV_SYS_MKDIR, "/dir"));
    ASSERT_EQ(MINIRV_OK, invoke_path(MINIRV_SYS_CHDIR, "/dir"));
    ASSERT_EQ(MINIRV_EBUSY, invoke_path(MINIRV_SYS_UNLINK, "/dir"));
    file = (file_descriptor_t)invoke_path(MINIRV_SYS_CREATE, "child");
    ASSERT_EQ(3, file);
    ASSERT_EQ(MINIRV_EBUSY, invoke_path(MINIRV_SYS_UNLINK, "child"));
    ASSERT_EQ(MINIRV_OK, invoke_close(file));
    ASSERT_EQ(MINIRV_OK, invoke_path(MINIRV_SYS_UNLINK, "child"));
    ASSERT_EQ(MINIRV_OK, invoke_path(MINIRV_SYS_CHDIR, "/"));
    ASSERT_EQ(MINIRV_OK, invoke_path(MINIRV_SYS_UNLINK, "/dir"));

    memset(descriptors, 0xff, sizeof(descriptors));
    mock_syscall_set_address(0, (vaddr_t)descriptors);
    ASSERT_EQ(MINIRV_OK, mock_syscall_invoke(MINIRV_SYS_PIPE));
    ASSERT_EQ(3, descriptors[0]);
    ASSERT_EQ(4, descriptors[1]);
    ASSERT_EQ(5, invoke_transfer(
        MINIRV_SYS_WRITE, descriptors[1], "pipe!", 5));
    memset(result, 0, sizeof(result));
    ASSERT_EQ(5, invoke_transfer(
        MINIRV_SYS_READ, descriptors[0], result, 5));
    ASSERT_MEM_EQ("pipe!", result, 5U);
    ASSERT_EQ(MINIRV_OK, invoke_close(descriptors[1]));
    ASSERT_EQ(MINIRV_OK, invoke_close(descriptors[0]));
    finish_filesystem();
}

static void test_error_paths(void)
{
    char too_long[MINIRV_MAX_PATH_LENGTH + 1U];
    file_descriptor_t descriptors[2];

    TEST("invalid descriptors, arguments and user copies preserve errors");
    prepare_filesystem();
    ASSERT_EQ(MINIRV_EBADF, invoke_close(12));
    ASSERT_EQ(MINIRV_EBADF, invoke_transfer(
        MINIRV_SYS_READ, 12, descriptors, 1));
    ASSERT_EQ(MINIRV_EINVAL, invoke_transfer(
        MINIRV_SYS_WRITE, 1, descriptors, -1));
    ASSERT_EQ(MINIRV_EINVAL, invoke_path(MINIRV_SYS_CREATE, ""));
    memset(too_long, 'x', sizeof(too_long));
    too_long[sizeof(too_long) - 1U] = '\0';
    ASSERT_EQ(
        MINIRV_ENAMETOOLONG,
        invoke_path(MINIRV_SYS_CREATE, too_long));
    mock_syscall_set_address(0, (vaddr_t)"/missing");
    mock_syscall_set_i32(1, MINIRV_OPEN_READ | 0x40);
    ASSERT_EQ(MINIRV_EINVAL, mock_syscall_invoke(MINIRV_SYS_OPEN));

    mock_usercopy_mode = MINIRV_EFAULT;
    mock_syscall_set_address(0, (vaddr_t)descriptors);
    ASSERT_EQ(MINIRV_EFAULT, mock_syscall_invoke(MINIRV_SYS_PIPE));
    mock_usercopy_mode = 0;
    ASSERT_TRUE(process_io_acquire_file(test_io, 3) == 0);
    ASSERT_TRUE(process_io_acquire_file(test_io, 4) == 0);
    finish_filesystem();
}

int main(void)
{
    printf("=== File Syscall Tests ===\n\n");
    TEST_BEGIN();

    test_registration();
    test_regular_file_lifecycle();
    test_directory_and_pipe();
    test_readdir();
    test_error_paths();

    TEST_END();
    return tests_failed == 0 ? 0 : 1;
}
