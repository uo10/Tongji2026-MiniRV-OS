#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include "kernel/io/filesystem/fs_format.h"

/*
 * Block 0 保留；
 * Block 1 存放超级块。
 */
#define MINIRV_RESERVED_BLOCK 0U
#define MINIRV_SUPERBLOCK_BLOCK 1U

/*
 * 将错误信息输出后立即终止程序。
 */
static void fatal(const char *message)
{
    fprintf(stderr, "mkfs: %s\n", message);
    exit(EXIT_FAILURE);
}

/*
 * 输出系统调用错误并终止程序。
 */
static void fatal_errno(const char *operation)
{
    fprintf(
        stderr,
        "mkfs: %s failed: %s\n",
        operation,
        strerror(errno));

    exit(EXIT_FAILURE);
}

/* mkfs 当前只在小端宿主机上直接写入冻结的磁盘结构。 */
static void verify_host_byte_order(void)
{
    const uint16_t value = 1U;

    if (*(const uint8_t *)&value != 1U)
    {
        fatal("this mkfs requires a little-endian host");
    }
}

/*
 * 解析无符号 32 位整数。
 */
static u32 parse_u32(const char *text)
{
    char *end = NULL;
    unsigned long value;

    errno = 0;
    value = strtoul(text, &end, 10);

    if (errno != 0)
    {
        fatal_errno("strtoul");
    }

    if (end == text || *end != '\0')
    {
        fatal("invalid block count");
    }

    if (value == 0 || value > UINT32_MAX)
    {
        fatal("block count is out of range");
    }

    return (u32)value;
}

/*
 * 向 fs.img 的指定块写入一整个文件系统块。
 */
static void write_block(
    int image_fd,
    u32 block_number,
    const void *block_data)
{
    off_t offset;
    ssize_t written;

    offset =
        (off_t)block_number *
        (off_t)MINIRV_FS_BLOCK_SIZE;

    written = pwrite(
        image_fd,
        block_data,
        MINIRV_FS_BLOCK_SIZE,
        offset);

    if (written < 0)
    {
        fatal_errno("pwrite");
    }

    if ((usize)written != MINIRV_FS_BLOCK_SIZE)
    {
        fatal("short block write");
    }
}

/*
 * 从 fs.img 的指定块读取一整个文件系统块。
 *
 * 当前 mkfs 主流程不一定会使用，
 * 但后续可以用于自校验。
 */
static void read_block(
    int image_fd,
    u32 block_number,
    void *block_data)
{
    off_t offset;
    ssize_t bytes_read;

    offset =
        (off_t)block_number *
        (off_t)MINIRV_FS_BLOCK_SIZE;

    bytes_read = pread(
        image_fd,
        block_data,
        MINIRV_FS_BLOCK_SIZE,
        offset);

    if (bytes_read < 0)
    {
        fatal_errno("pread");
    }

    if ((usize)bytes_read != MINIRV_FS_BLOCK_SIZE)
    {
        fatal("short block read");
    }
}

/*
 * 将目录项名称写入固定长度的 name 字段。
 */
static void set_directory_name(
    char destination[MINIRV_FS_NAME_MAX],
    const char *source)
{
    usize source_length;

    memset(destination, 0, MINIRV_FS_NAME_MAX);

    source_length = strlen(source);

    if (source_length > MINIRV_FS_NAME_MAX)
    {
        fatal("directory name is too long");
    }

    memcpy(destination, source, source_length);
}

/*
 * 返回每个磁盘块可以容纳多少个 disk inode。
 */
static u32 inodes_per_block(void)
{
    return MINIRV_FS_BLOCK_SIZE /
           (u32)sizeof(struct minirv_disk_inode);
}

/*
 * 返回一个 bitmap 块能够表示多少个磁盘块。
 *
 * 一个字节 8 位，因此：
 *
 * 1024 字节 × 8 = 8192 个磁盘块。
 */
static u32 blocks_per_bitmap_block(void)
{
    return MINIRV_FS_BLOCK_SIZE * 8U;
}

/*
 * 设置某个磁盘块在 bitmap 中的占用位。
 *
 * bitmap 参数表示完整 bitmap 区在内存中的内容。
 */
static void bitmap_mark_used(
    u8 *bitmap,
    u32 block_number)
{
    u32 byte_index;
    u32 bit_index;

    byte_index = block_number / 8U;
    bit_index = block_number % 8U;

    bitmap[byte_index] |= (u8)(1U << bit_index);
}

/*
 * 将某个磁盘 inode 写入 inode 区。
 *
 * inode_number 从 0 开始计算位置，
 * 但 inode 0 在 MiniRV-OS 中保留不用。
 */
static void write_disk_inode(
    int image_fd,
    const struct minirv_superblock *superblock,
    u32 inode_number,
    const struct minirv_disk_inode *inode)
{
    u32 per_block;
    u32 block_number;
    u32 index_in_block;
    u8 block[MINIRV_FS_BLOCK_SIZE];
    usize inode_offset;

    if (inode_number >= superblock->inode_count)
    {
        fatal("inode number is out of range");
    }

    per_block = inodes_per_block();

    block_number =
        superblock->inode_start +
        inode_number / per_block;

    index_in_block =
        inode_number % per_block;

    read_block(image_fd, block_number, block);

    inode_offset =
        (usize)index_in_block *
        sizeof(struct minirv_disk_inode);

    memcpy(
        block + inode_offset,
        inode,
        sizeof(*inode));

    write_block(image_fd, block_number, block);
}

/*
 * 根据总块数计算磁盘布局。
 */
static struct minirv_superblock build_superblock(
    u32 total_blocks)
{
    struct minirv_superblock superblock;
    u32 inode_blocks;
    u32 bitmap_blocks;
    u32 data_start;

    memset(&superblock, 0, sizeof(superblock));

    inode_blocks = MINIRV_DIV_ROUND_UP(
        MINIRV_FS_INODE_COUNT,
        inodes_per_block());

    bitmap_blocks = MINIRV_DIV_ROUND_UP(
        total_blocks,
        blocks_per_bitmap_block());

    /*
     * 布局：
     *
     * Block 0：保留
     * Block 1：Superblock
     * Block 2...：inode 区
     * 后面：bitmap 区
     * 剩余：data 区
     */
    superblock.magic = MINIRV_FS_MAGIC;
    superblock.format_version =
        MINIRV_FS_FORMAT_VERSION;
    superblock.total_blocks = total_blocks;
    superblock.block_size = MINIRV_FS_BLOCK_SIZE;

    superblock.inode_count =
        MINIRV_FS_INODE_COUNT;

    superblock.inode_start = 2U;
    superblock.inode_blocks = inode_blocks;

    superblock.bitmap_start =
        superblock.inode_start +
        superblock.inode_blocks;

    superblock.bitmap_blocks =
        bitmap_blocks;

    data_start =
        superblock.bitmap_start +
        superblock.bitmap_blocks;

    if (data_start >= total_blocks)
    {
        fatal(
            "filesystem image is too small "
            "for metadata regions");
    }

    superblock.data_start = data_start;
    superblock.data_blocks =
        total_blocks - data_start;

    return superblock;
}

/*
 * 将超级块写入 Block 1。
 */
static void write_superblock(
    int image_fd,
    const struct minirv_superblock *superblock)
{
    u8 block[MINIRV_FS_BLOCK_SIZE];

    memset(block, 0, sizeof(block));

    memcpy(
        block,
        superblock,
        sizeof(*superblock));

    write_block(
        image_fd,
        MINIRV_SUPERBLOCK_BLOCK,
        block);
}

/*
 * 初始化根 inode。
 *
 * 根目录的第一个数据块固定使用 data_start。
 */
static void initialize_root_inode(
    int image_fd,
    const struct minirv_superblock *superblock)
{
    struct minirv_disk_inode root_inode;

    memset(&root_inode, 0, sizeof(root_inode));

    root_inode.type =
        MINIRV_INODE_DIRECTORY;

    root_inode.major = 0;
    root_inode.minor = 0;

    /*
     * "." 和 ".." 都指向根目录。
     *
     * 这里 link_count 使用 2。
     */
    root_inode.link_count = 2;

    root_inode.size =
        2U *
        (u32)sizeof(struct minirv_dir_entry);

    root_inode.blocks[0] =
        superblock->data_start;

    write_disk_inode(
        image_fd,
        superblock,
        MINIRV_FS_ROOT_INODE,
        &root_inode);
}

/*
 * 初始化根目录数据块。
 *
 * 根目录最初包含：
 *
 * .   -> inode 1
 * ..  -> inode 1
 */
static void initialize_root_directory(
    int image_fd,
    const struct minirv_superblock *superblock)
{
    u8 block[MINIRV_FS_BLOCK_SIZE];
    struct minirv_dir_entry entries[2];

    memset(block, 0, sizeof(block));

    memset(entries, 0, sizeof(entries));

    entries[0].inode_number =
        MINIRV_FS_ROOT_INODE;

    set_directory_name(
        entries[0].name,
        ".");

    entries[1].inode_number =
        MINIRV_FS_ROOT_INODE;

    set_directory_name(
        entries[1].name,
        "..");

    memcpy(block, entries, sizeof(entries));

    write_block(
        image_fd,
        superblock->data_start,
        block);
}

/*
 * 初始化 bitmap。
 *
 * 下列块需要标记为已经使用：
 *
 * Block 0；
 * Superblock；
 * 所有 inode 块；
 * 所有 bitmap 块；
 * 根目录的第一个数据块。
 */
static void initialize_bitmap(
    int image_fd,
    const struct minirv_superblock *superblock)
{
    usize bitmap_size;
    u8 *bitmap;
    u32 block_number;
    u32 bitmap_index;
    uint64_t bitmap_capacity;
    uint64_t tail_block;

    bitmap_size =
        (usize)superblock->bitmap_blocks *
        MINIRV_FS_BLOCK_SIZE;

    bitmap = calloc(1, bitmap_size);

    if (bitmap == NULL)
    {
        fatal("cannot allocate bitmap");
    }

    /*
     * 从 Block 0 到 data_start - 1
     * 全部属于文件系统元数据区域。
     */
    for (
        block_number = 0;
        block_number < superblock->data_start;
        block_number++)
    {
        bitmap_mark_used(
            bitmap,
            block_number);
    }

    /*
     * 根目录使用 data_start 作为第一个数据块。
     */
    bitmap_mark_used(
        bitmap,
        superblock->data_start);

    /* 不存在的尾部块必须标记为占用，避免分配器越过镜像末尾。 */
    bitmap_capacity =
        (uint64_t)superblock->bitmap_blocks *
        (uint64_t)blocks_per_bitmap_block();

    for (
        tail_block = superblock->total_blocks;
        tail_block < bitmap_capacity;
        tail_block++)
    {
        bitmap_mark_used(bitmap, (u32)tail_block);
    }

    /*
     * 将内存中的 bitmap 分块写入磁盘。
     */
    for (
        bitmap_index = 0;
        bitmap_index < superblock->bitmap_blocks;
        bitmap_index++)
    {
        write_block(
            image_fd,
            superblock->bitmap_start +
                bitmap_index,
            bitmap +
                (usize)bitmap_index *
                    MINIRV_FS_BLOCK_SIZE);
    }

    free(bitmap);
}

/*
 * 创建固定大小、全部清零的镜像。
 */
static int create_image(
    const char *image_path,
    u32 total_blocks)
{
    int image_fd;
    off_t image_size;
    uint64_t image_size_u64;

    image_fd = open(
        image_path,
        O_CREAT | O_TRUNC | O_RDWR,
        0644);

    if (image_fd < 0)
    {
        fatal_errno("open");
    }

    image_size_u64 =
        (uint64_t)total_blocks *
        (uint64_t)MINIRV_FS_BLOCK_SIZE;

    image_size = (off_t)image_size_u64;

    if (image_size < 0 ||
        (uint64_t)image_size != image_size_u64)
    {
        close(image_fd);
        fatal("filesystem image is too large for this host");
    }

    if (ftruncate(image_fd, image_size) < 0)
    {
        close(image_fd);
        fatal_errno("ftruncate");
    }

    return image_fd;
}

/*
 * 打印文件系统布局。
 */
static void print_layout(
    const struct minirv_superblock *superblock)
{
    printf("MiniRV-OS filesystem image created\n");
    printf(
        "  magic          : 0x%08x\n",
        superblock->magic);
    printf(
        "  format version : %u\n",
        superblock->format_version);
    printf(
        "  total blocks   : %u\n",
        superblock->total_blocks);
    printf(
        "  block size     : %u\n",
        superblock->block_size);
    printf(
        "  inode count    : %u\n",
        superblock->inode_count);
    printf(
        "  inode start    : %u\n",
        superblock->inode_start);
    printf(
        "  inode blocks   : %u\n",
        superblock->inode_blocks);
    printf(
        "  bitmap start   : %u\n",
        superblock->bitmap_start);
    printf(
        "  bitmap blocks  : %u\n",
        superblock->bitmap_blocks);
    printf(
        "  data start     : %u\n",
        superblock->data_start);
    printf(
        "  data blocks    : %u\n",
        superblock->data_blocks);
}

/*
 * mkfs 程序入口。
 *
 * 使用方式：
 *
 * ./build/mkfs fs.img 4096
 */
int main(int argc, char **argv)
{
    const char *image_path;
    u32 total_blocks;
    int image_fd;
    struct minirv_superblock superblock;

    if (argc != 3)
    {
        fprintf(
            stderr,
            "usage: %s <image-path> <total-blocks>\n",
            argv[0]);

        return EXIT_FAILURE;
    }

    verify_host_byte_order();

    image_path = argv[1];
    total_blocks = parse_u32(argv[2]);

    superblock =
        build_superblock(total_blocks);

    image_fd =
        create_image(
            image_path,
            total_blocks);

    /*
     * 写入顺序：
     *
     * 1. Superblock
     * 2. 根 inode
     * 3. 根目录数据
     * 4. Bitmap
     */
    write_superblock(
        image_fd,
        &superblock);

    initialize_root_inode(
        image_fd,
        &superblock);

    initialize_root_directory(
        image_fd,
        &superblock);

    initialize_bitmap(
        image_fd,
        &superblock);

    if (fsync(image_fd) < 0)
    {
        close(image_fd);
        fatal_errno("fsync");
    }

    if (close(image_fd) < 0)
    {
        fatal_errno("close");
    }

    print_layout(&superblock);

    return EXIT_SUCCESS;
}
