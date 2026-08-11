#include <stdio.h>
#include <string.h>

#include "../../kernel/include/api/io/process_io.h"
#include "../../kernel/include/base/error.h"
#include "../../kernel/io/filesystem/file_internal.h"
#include "../../kernel/io/filesystem/fs_format.h"
#include "../../kernel/io/filesystem/inode_internal.h"
#include "../../kernel/io/process_io/process_io_internal.h"
#include "mocks/mock_memory.h"
#include "mocks/mock_superblock.h"
#include "test_utils.h"

static struct minirv_superblock test_superblock;

static void prepare_process_io(void)
{
    memset(&test_superblock, 0, sizeof(test_superblock));
    test_superblock.inode_count = 64U;
    test_superblock.inode_start = 2U;
    test_superblock.inode_blocks = 4U;
    mock_superblock_set(&test_superblock);
    mock_memory_reset();
    ASSERT_EQ(MINIRV_OK, inode_system_init());
    ASSERT_EQ(MINIRV_OK, vfs_file_system_init());
}

static void test_create_standard_descriptors(void)
{
    struct process_io *io;
    struct vfs_file *input;
    struct vfs_file *output;
    struct vfs_file *error_output;
    struct minirv_inode *cwd;

    TEST("create installs root cwd and console descriptors 0, 1, 2");
    prepare_process_io();
    io = process_io_create();
    ASSERT_TRUE(io != 0);
    ASSERT_EQ(1, mock_memory_allocated_pages);

    input = process_io_acquire_file(io, 0);
    output = process_io_acquire_file(io, 1);
    error_output = process_io_acquire_file(io, 2);
    ASSERT_TRUE(input != 0);
    ASSERT_TRUE(output != 0);
    ASSERT_TRUE(error_output == output);
    ASSERT_TRUE(process_io_acquire_file(io, 3) == 0);
    ASSERT_EQ(MINIRV_OK, process_io_acquire_cwd(io, &cwd));
    ASSERT_EQ(MINIRV_FS_ROOT_INODE, cwd->number);

    ASSERT_EQ(MINIRV_OK, inode_put(cwd));
    vfs_file_close(error_output);
    vfs_file_close(output);
    vfs_file_close(input);
    process_io_destroy(io);
    ASSERT_EQ(0, mock_memory_allocated_pages);
}

static void test_descriptor_install_close_and_dup(void)
{
    struct process_io *io;
    struct vfs_file *file;
    struct vfs_file *original;
    struct vfs_file *duplicate;
    file_descriptor_t descriptor;
    file_descriptor_t duplicated;

    TEST("install uses lowest fd, close reuses it and dup shares object");
    prepare_process_io();
    io = process_io_create();
    ASSERT_TRUE(io != 0);
    ASSERT_EQ(MINIRV_OK, vfs_file_get_console(0, &file));
    descriptor = process_io_install_file(io, file);
    ASSERT_EQ(3, descriptor);
    duplicated = process_io_duplicate_file(io, descriptor);
    ASSERT_EQ(4, duplicated);

    original = process_io_acquire_file(io, descriptor);
    duplicate = process_io_acquire_file(io, duplicated);
    ASSERT_TRUE(original == duplicate);
    vfs_file_close(duplicate);
    vfs_file_close(original);
    ASSERT_EQ(MINIRV_OK, process_io_close_file(io, descriptor));
    ASSERT_EQ(MINIRV_EBADF, process_io_close_file(io, descriptor));

    ASSERT_EQ(MINIRV_OK, vfs_file_get_console(0, &file));
    ASSERT_EQ(3, process_io_install_file(io, file));
    process_io_destroy(io);
    ASSERT_EQ(0, mock_memory_allocated_pages);
}

static void test_clone_shares_files_and_copies_cwd(void)
{
    struct process_io *parent;
    struct process_io *child;
    struct minirv_inode *directory;
    struct minirv_inode *root;
    struct minirv_inode *parent_cwd;
    struct minirv_inode *child_cwd;
    struct vfs_file *parent_file;
    struct vfs_file *child_file;

    TEST("clone shares file objects but owns an independent cwd reference");
    prepare_process_io();
    parent = process_io_create();
    ASSERT_TRUE(parent != 0);
    ASSERT_EQ(MINIRV_OK, inode_get(2U, &directory));
    ASSERT_EQ(MINIRV_OK, process_io_replace_cwd(parent, directory));
    child = process_io_clone(parent);
    ASSERT_TRUE(child != 0);
    ASSERT_EQ(2, mock_memory_allocated_pages);

    parent_file = process_io_acquire_file(parent, 1);
    child_file = process_io_acquire_file(child, 1);
    ASSERT_TRUE(parent_file == child_file);
    vfs_file_close(child_file);
    vfs_file_close(parent_file);

    ASSERT_EQ(MINIRV_OK, process_io_acquire_cwd(parent, &parent_cwd));
    ASSERT_EQ(MINIRV_OK, process_io_acquire_cwd(child, &child_cwd));
    ASSERT_TRUE(parent_cwd == child_cwd);
    ASSERT_EQ(2, parent_cwd->number);
    ASSERT_EQ(MINIRV_OK, inode_put(parent_cwd));
    ASSERT_EQ(MINIRV_OK, inode_put(child_cwd));

    ASSERT_EQ(MINIRV_OK, inode_get(MINIRV_FS_ROOT_INODE, &root));
    ASSERT_EQ(MINIRV_OK, process_io_replace_cwd(parent, root));
    ASSERT_EQ(MINIRV_OK, process_io_acquire_cwd(parent, &parent_cwd));
    ASSERT_EQ(MINIRV_OK, process_io_acquire_cwd(child, &child_cwd));
    ASSERT_EQ(MINIRV_FS_ROOT_INODE, parent_cwd->number);
    ASSERT_EQ(2, child_cwd->number);
    ASSERT_EQ(MINIRV_OK, inode_put(parent_cwd));
    ASSERT_EQ(MINIRV_OK, inode_put(child_cwd));

    process_io_destroy(child);
    process_io_destroy(parent);
    ASSERT_EQ(0, mock_memory_allocated_pages);
}

static void test_fd_exhaustion_and_pair_atomicity(void)
{
    struct process_io *io;
    struct vfs_file *file;
    struct vfs_file *reader;
    struct vfs_file *writer;
    file_descriptor_t descriptors[2];
    u32 index;

    TEST("fd exhaustion returns EMFILE and pair install is atomic");
    prepare_process_io();
    io = process_io_create();
    ASSERT_TRUE(io != 0);
    for (index = 3U; index < 15U; index++)
    {
        ASSERT_EQ(MINIRV_OK, vfs_file_get_console(0, &file));
        ASSERT_EQ(index, process_io_install_file(io, file));
    }
    ASSERT_EQ(MINIRV_OK, vfs_file_create_pipe(&reader, &writer));
    ASSERT_EQ(
        MINIRV_EMFILE,
        process_io_install_pair(io, reader, writer, descriptors));
    ASSERT_TRUE(process_io_acquire_file(io, 15) == 0);
    vfs_file_close(writer);
    vfs_file_close(reader);

    ASSERT_EQ(MINIRV_OK, vfs_file_get_console(0, &file));
    ASSERT_EQ(15, process_io_install_file(io, file));
    ASSERT_EQ(MINIRV_OK, vfs_file_get_console(0, &file));
    ASSERT_EQ(MINIRV_EMFILE, process_io_install_file(io, file));
    vfs_file_close(file);
    ASSERT_EQ(MINIRV_EMFILE, process_io_duplicate_file(io, 1));
    process_io_destroy(io);
    ASSERT_EQ(0, mock_memory_allocated_pages);
}

static void test_allocation_failure(void)
{
    struct process_io *io;
    struct process_io *clone;

    TEST("page allocation failures return null without leaks");
    prepare_process_io();
    mock_memory_fail_allocations = 1;
    ASSERT_TRUE(process_io_create() == 0);
    ASSERT_EQ(0, mock_memory_allocated_pages);

    mock_memory_fail_allocations = 0;
    io = process_io_create();
    ASSERT_TRUE(io != 0);
    mock_memory_fail_allocations = 1;
    clone = process_io_clone(io);
    ASSERT_TRUE(clone == 0);
    ASSERT_EQ(1, mock_memory_allocated_pages);
    process_io_destroy(io);
    ASSERT_EQ(0, mock_memory_allocated_pages);
}

int main(void)
{
    printf("=== Process I/O Tests ===\n\n");
    TEST_BEGIN();

    test_create_standard_descriptors();
    test_descriptor_install_close_and_dup();
    test_clone_shares_files_and_copies_cwd();
    test_fd_exhaustion_and_pair_atomicity();
    test_allocation_failure();

    TEST_END();
    return tests_failed == 0 ? 0 : 1;
}
