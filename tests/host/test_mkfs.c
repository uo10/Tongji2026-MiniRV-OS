#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../../kernel/io/filesystem/fs_format.h"
#include "test_utils.h"

static char test_image_path[] = "/tmp/minirv-mkfs-test-XXXXXX";

static int run_mkfs(
    const char *mkfs_path,
    const char *image_path,
    const char *block_count)
{
    pid_t child;
    pid_t waited;
    int status;

    child = fork();
    if (child < 0)
    {
        perror("fork");
        exit(EXIT_FAILURE);
    }

    if (child == 0)
    {
        int null_fd = open("/dev/null", O_WRONLY);

        if (null_fd >= 0)
        {
            (void)dup2(null_fd, STDOUT_FILENO);
            (void)dup2(null_fd, STDERR_FILENO);
            (void)close(null_fd);
        }

        if (block_count == NULL)
        {
            execl(mkfs_path, mkfs_path, (char *)NULL);
        }
        else
        {
            execl(
                mkfs_path,
                mkfs_path,
                image_path,
                block_count,
                (char *)NULL);
        }

        _exit(127);
    }

    do
    {
        waited = waitpid(child, &status, 0);
    } while (waited < 0 && errno == EINTR);

    if (waited < 0)
    {
        return -1;
    }

    if (!WIFEXITED(status))
    {
        return -1;
    }

    return WEXITSTATUS(status);
}

static void read_exact(
    int file_descriptor,
    void *destination,
    usize length,
    off_t offset)
{
    u8 *next = destination;
    usize remaining = length;

    while (remaining > 0U)
    {
        ssize_t bytes_read = pread(
            file_descriptor,
            next,
            (size_t)remaining,
            offset);

        if (bytes_read <= 0)
        {
            perror("pread");
            exit(EXIT_FAILURE);
        }

        next += bytes_read;
        remaining -= (usize)bytes_read;
        offset += bytes_read;
    }
}

static int bitmap_is_used(const u8 *bitmap, u32 block_number)
{
    return (bitmap[block_number / 8U] &
            (u8)(1U << (block_number % 8U))) != 0U;
}

static struct minirv_disk_inode read_inode(
    int image_fd,
    const struct minirv_superblock *superblock,
    u32 inode_number)
{
    struct minirv_disk_inode inode;
    u32 inodes_per_block =
        MINIRV_FS_BLOCK_SIZE /
        (u32)sizeof(struct minirv_disk_inode);
    u32 block_number =
        superblock->inode_start +
        inode_number / inodes_per_block;
    u32 index = inode_number % inodes_per_block;
    off_t offset =
        (off_t)block_number * MINIRV_FS_BLOCK_SIZE +
        (off_t)index * sizeof(inode);

    read_exact(image_fd, &inode, sizeof(inode), offset);
    return inode;
}

static void test_default_layout(const char *mkfs_path)
{
    int image_fd;
    struct stat image_stat;
    struct minirv_superblock superblock;
    u8 raw_magic[sizeof(u32)];
    const u8 expected_magic[] = {0x46U, 0x56U, 0x52U, 0x4dU};

    TEST("mkfs creates the default image");
    ASSERT_EQ(0, run_mkfs(mkfs_path, test_image_path, "4096"));

    image_fd = open(test_image_path, O_RDONLY);
    ASSERT_TRUE(image_fd >= 0);
    ASSERT_EQ(0, fstat(image_fd, &image_stat));
    ASSERT_EQ(4096LL * MINIRV_FS_BLOCK_SIZE, image_stat.st_size);

    read_exact(
        image_fd,
        &superblock,
        sizeof(superblock),
        MINIRV_FS_BLOCK_SIZE);
    read_exact(
        image_fd,
        raw_magic,
        sizeof(raw_magic),
        MINIRV_FS_BLOCK_SIZE);

    ASSERT_MEM_EQ(expected_magic, raw_magic, sizeof(raw_magic));
    ASSERT_EQ(MINIRV_FS_MAGIC, superblock.magic);
    ASSERT_EQ(MINIRV_FS_FORMAT_VERSION, superblock.format_version);
    ASSERT_EQ(4096, superblock.total_blocks);
    ASSERT_EQ(MINIRV_FS_BLOCK_SIZE, superblock.block_size);
    ASSERT_EQ(MINIRV_FS_INODE_COUNT, superblock.inode_count);
    ASSERT_EQ(2, superblock.inode_start);
    ASSERT_EQ(13, superblock.inode_blocks);
    ASSERT_EQ(15, superblock.bitmap_start);
    ASSERT_EQ(1, superblock.bitmap_blocks);
    ASSERT_EQ(16, superblock.data_start);
    ASSERT_EQ(4080, superblock.data_blocks);
    ASSERT_EQ(
        524288,
        MINIRV_DIV_ROUND_UP(UINT32_MAX, MINIRV_FS_BLOCK_SIZE * 8U));

    ASSERT_EQ(0, close(image_fd));
}

static void test_inode_and_root_directory(void)
{
    int image_fd;
    struct minirv_superblock superblock;
    struct minirv_disk_inode inode;
    const struct minirv_disk_inode zero_inode = {0};
    struct minirv_dir_entry entries[2];
    u32 inode_number;
    int unused_inodes_are_zero = 1;

    TEST("inode region and root directory");
    image_fd = open(test_image_path, O_RDONLY);
    ASSERT_TRUE(image_fd >= 0);

    read_exact(
        image_fd,
        &superblock,
        sizeof(superblock),
        MINIRV_FS_BLOCK_SIZE);

    for (inode_number = 0;
         inode_number < superblock.inode_count;
         inode_number++)
    {
        inode = read_inode(image_fd, &superblock, inode_number);
        if (inode_number != MINIRV_FS_ROOT_INODE &&
            memcmp(&inode, &zero_inode, sizeof(inode)) != 0)
        {
            unused_inodes_are_zero = 0;
            break;
        }
    }
    ASSERT_TRUE(unused_inodes_are_zero);

    inode = read_inode(
        image_fd,
        &superblock,
        MINIRV_FS_ROOT_INODE);
    ASSERT_EQ(MINIRV_INODE_DIRECTORY, inode.type);
    ASSERT_EQ(0, inode.major);
    ASSERT_EQ(0, inode.minor);
    ASSERT_EQ(2, inode.link_count);
    ASSERT_EQ(2U * sizeof(struct minirv_dir_entry), inode.size);
    ASSERT_EQ(superblock.data_start, inode.blocks[0]);
    ASSERT_EQ(0, inode.blocks[1]);

    read_exact(
        image_fd,
        entries,
        sizeof(entries),
        (off_t)superblock.data_start * MINIRV_FS_BLOCK_SIZE);
    ASSERT_EQ(MINIRV_FS_ROOT_INODE, entries[0].inode_number);
    ASSERT_EQ(0, strcmp(entries[0].name, "."));
    ASSERT_EQ(MINIRV_FS_ROOT_INODE, entries[1].inode_number);
    ASSERT_EQ(0, strcmp(entries[1].name, ".."));

    ASSERT_EQ(0, close(image_fd));
}

static void test_bitmap(void)
{
    int image_fd;
    struct minirv_superblock superblock;
    u8 bitmap[MINIRV_FS_BLOCK_SIZE];
    u32 block_number;
    int allocation_map_is_correct = 1;
    int tail_is_reserved = 1;

    TEST("bitmap allocation and out-of-image tail");
    image_fd = open(test_image_path, O_RDONLY);
    ASSERT_TRUE(image_fd >= 0);

    read_exact(
        image_fd,
        &superblock,
        sizeof(superblock),
        MINIRV_FS_BLOCK_SIZE);
    read_exact(
        image_fd,
        bitmap,
        sizeof(bitmap),
        (off_t)superblock.bitmap_start * MINIRV_FS_BLOCK_SIZE);

    for (block_number = 0;
         block_number < superblock.total_blocks;
         block_number++)
    {
        int expected_used = block_number <= superblock.data_start;
        if (bitmap_is_used(bitmap, block_number) != expected_used)
        {
            allocation_map_is_correct = 0;
            break;
        }
    }
    ASSERT_TRUE(allocation_map_is_correct);

    for (block_number = superblock.total_blocks;
         block_number < MINIRV_FS_BLOCK_SIZE * 8U;
         block_number++)
    {
        if (!bitmap_is_used(bitmap, block_number))
        {
            tail_is_reserved = 0;
            break;
        }
    }
    ASSERT_TRUE(tail_is_reserved);
    ASSERT_EQ(0, close(image_fd));
}

static void test_invalid_arguments(const char *mkfs_path)
{
    TEST("mkfs rejects invalid arguments");
    ASSERT_TRUE(run_mkfs(mkfs_path, test_image_path, NULL) != 0);
    ASSERT_TRUE(run_mkfs(mkfs_path, test_image_path, "0") != 0);
    ASSERT_TRUE(run_mkfs(mkfs_path, test_image_path, "not-a-number") != 0);
    ASSERT_TRUE(run_mkfs(mkfs_path, test_image_path, "4294967296") != 0);
    ASSERT_TRUE(run_mkfs(mkfs_path, test_image_path, "16") != 0);
    ASSERT_EQ(0, run_mkfs(mkfs_path, test_image_path, "17"));
}

static void test_repeated_generation(const char *mkfs_path)
{
    int image_fd;
    struct stat image_stat;
    struct minirv_superblock superblock;

    TEST("mkfs repeatedly truncates and regenerates an image");
    ASSERT_EQ(0, run_mkfs(mkfs_path, test_image_path, "8193"));
    ASSERT_EQ(0, stat(test_image_path, &image_stat));
    ASSERT_EQ(8193LL * MINIRV_FS_BLOCK_SIZE, image_stat.st_size);

    image_fd = open(test_image_path, O_RDONLY);
    ASSERT_TRUE(image_fd >= 0);
    read_exact(
        image_fd,
        &superblock,
        sizeof(superblock),
        MINIRV_FS_BLOCK_SIZE);
    ASSERT_EQ(2, superblock.bitmap_blocks);
    ASSERT_EQ(17, superblock.data_start);
    ASSERT_EQ(0, close(image_fd));

    ASSERT_EQ(0, run_mkfs(mkfs_path, test_image_path, "4096"));
    ASSERT_EQ(0, stat(test_image_path, &image_stat));
    ASSERT_EQ(4096LL * MINIRV_FS_BLOCK_SIZE, image_stat.st_size);
}

int main(int argc, char **argv)
{
    int temporary_fd;

    if (argc != 2)
    {
        fprintf(stderr, "usage: %s <mkfs-binary>\n", argv[0]);
        return EXIT_FAILURE;
    }

    temporary_fd = mkstemp(test_image_path);
    if (temporary_fd < 0)
    {
        perror("mkstemp");
        return EXIT_FAILURE;
    }
    (void)close(temporary_fd);
    (void)unlink(test_image_path);

    TEST_BEGIN();
    test_default_layout(argv[1]);
    test_inode_and_root_directory();
    test_bitmap();
    test_invalid_arguments(argv[1]);
    test_repeated_generation(argv[1]);
    TEST_END();

    (void)unlink(test_image_path);
    return tests_failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
