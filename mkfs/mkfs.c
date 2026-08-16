#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#ifdef _WIN32
#include <io.h>
#define MINIRV_OPEN_BINARY _O_BINARY
#else
#define MINIRV_OPEN_BINARY 0
#endif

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

static ssize_t file_write_at(
    int file_descriptor,
    const void *buffer,
    usize length,
    off_t offset)
{
#ifdef _WIN32
    if (_lseeki64(
            file_descriptor,
            (__int64)offset,
            SEEK_SET) < 0)
    {
        return -1;
    }
    return (ssize_t)_write(
        file_descriptor,
        buffer,
        (unsigned int)length);
#else
    return pwrite(
        file_descriptor,
        buffer,
        length,
        offset);
#endif
}

static ssize_t file_read_at(
    int file_descriptor,
    void *buffer,
    usize length,
    off_t offset)
{
#ifdef _WIN32
    if (_lseeki64(
            file_descriptor,
            (__int64)offset,
            SEEK_SET) < 0)
    {
        return -1;
    }
    return (ssize_t)_read(
        file_descriptor,
        buffer,
        (unsigned int)length);
#else
    return pread(
        file_descriptor,
        buffer,
        length,
        offset);
#endif
}

static int file_resize(
    int file_descriptor,
    off_t length)
{
#ifdef _WIN32
    errno_t result = _chsize_s(
        file_descriptor,
        (__int64)length);

    if (result != 0)
    {
        errno = (int)result;
        return -1;
    }
    return 0;
#else
    return ftruncate(file_descriptor, length);
#endif
}

static int file_sync(int file_descriptor)
{
#ifdef _WIN32
    return _commit(file_descriptor);
#else
    return fsync(file_descriptor);
#endif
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

    written = file_write_at(
        image_fd,
        block_data,
        MINIRV_FS_BLOCK_SIZE,
        offset);

    if (written < 0)
    {
        fatal_errno("write block");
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

    bytes_read = file_read_at(
        image_fd,
        block_data,
        MINIRV_FS_BLOCK_SIZE,
        offset);

    if (bytes_read < 0)
    {
        fatal_errno("read block");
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

static struct minirv_disk_inode read_disk_inode(
    int image_fd,
    const struct minirv_superblock *superblock,
    u32 inode_number)
{
    struct minirv_disk_inode inode;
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
    block_number = superblock->inode_start + inode_number / per_block;
    index_in_block = inode_number % per_block;
    inode_offset = (usize)index_in_block * sizeof(inode);
    read_block(image_fd, block_number, block);
    memcpy(&inode, block + inode_offset, sizeof(inode));
    return inode;
}

static u32 allocate_image_block(
    const struct minirv_superblock *superblock,
    u32 *next_block)
{
    u32 result;

    if (*next_block >= superblock->total_blocks)
    {
        fatal("filesystem image has no space for input files");
    }
    result = *next_block;
    (*next_block)++;
    return result;
}

static void read_host_file_block(
    int host_fd,
    u8 block[MINIRV_FS_BLOCK_SIZE],
    usize requested)
{
    usize completed;
    ssize_t bytes_read;

    memset(block, 0, MINIRV_FS_BLOCK_SIZE);
    completed = 0U;
    while (completed < requested)
    {
        bytes_read = read(host_fd, block + completed, requested - completed);
        if (bytes_read < 0)
        {
            fatal_errno("read input file");
        }
        if (bytes_read == 0)
        {
            fatal("input file changed while being copied");
        }
        completed += (usize)bytes_read;
    }
}

static void add_root_directory_entry(
    int image_fd,
    const struct minirv_superblock *superblock,
    u32 entry_index,
    u32 inode_number,
    const char *name)
{
    struct minirv_disk_inode root_inode;
    struct minirv_dir_entry entries[
        MINIRV_FS_BLOCK_SIZE / sizeof(struct minirv_dir_entry)];

    if (entry_index >= MINIRV_FS_BLOCK_SIZE / sizeof(entries[0]))
    {
        fatal("too many root directory input files");
    }
    read_block(image_fd, superblock->data_start, entries);
    if (entries[entry_index].inode_number != 0U)
    {
        fatal("duplicate root directory entry");
    }
    entries[entry_index].inode_number = inode_number;
    set_directory_name(entries[entry_index].name, name);
    write_block(image_fd, superblock->data_start, entries);

    root_inode = read_disk_inode(
        image_fd, superblock, MINIRV_FS_ROOT_INODE);
    root_inode.size =
        (entry_index + 1U) * (u32)sizeof(struct minirv_dir_entry);
    write_disk_inode(
        image_fd, superblock, MINIRV_FS_ROOT_INODE, &root_inode);
}

static void install_regular_file(
    int image_fd,
    const struct minirv_superblock *superblock,
    const char *host_path,
    const char *target_name,
    u32 inode_number,
    u32 directory_entry,
    u32 *next_block)
{
    struct minirv_disk_inode inode;
    struct stat status;
    u32 indirect_entries[MINIRV_FS_BLOCK_SIZE / sizeof(u32)];
    u8 data[MINIRV_FS_BLOCK_SIZE];
    u64 maximum_size;
    u64 remaining;
    usize requested;
    u32 logical_block;
    u32 data_block;
    int host_fd;

    host_fd = open(
        host_path,
        O_RDONLY | MINIRV_OPEN_BINARY);
    if (host_fd < 0)
    {
        fatal_errno("open input file");
    }
    if (fstat(host_fd, &status) < 0)
    {
        close(host_fd);
        fatal_errno("fstat input file");
    }
    maximum_size =
        ((u64)MINIRV_FS_DIRECT_BLOCKS +
         (u64)(MINIRV_FS_BLOCK_SIZE / sizeof(u32))) *
        MINIRV_FS_BLOCK_SIZE;
    if (!S_ISREG(status.st_mode) || status.st_size < 0 ||
        (u64)status.st_size > maximum_size ||
        (u64)status.st_size > UINT32_MAX)
    {
        close(host_fd);
        fatal("input must be a supported regular file");
    }

    memset(&inode, 0, sizeof(inode));
    memset(indirect_entries, 0, sizeof(indirect_entries));
    inode.type = MINIRV_INODE_FILE;
    inode.link_count = 1U;
    inode.size = (u32)status.st_size;
    remaining = (u64)status.st_size;
    logical_block = 0U;
    while (remaining != 0U)
    {
        if (
            logical_block == MINIRV_FS_DIRECT_BLOCKS &&
            inode.blocks[MINIRV_FS_DIRECT_BLOCKS] == 0U)
        {
            inode.blocks[MINIRV_FS_DIRECT_BLOCKS] =
                allocate_image_block(superblock, next_block);
        }
        data_block = allocate_image_block(superblock, next_block);
        if (logical_block < MINIRV_FS_DIRECT_BLOCKS)
        {
            inode.blocks[logical_block] = data_block;
        }
        else
        {
            indirect_entries[
                logical_block - MINIRV_FS_DIRECT_BLOCKS] = data_block;
        }
        requested = remaining > MINIRV_FS_BLOCK_SIZE
            ? MINIRV_FS_BLOCK_SIZE
            : (usize)remaining;
        read_host_file_block(host_fd, data, requested);
        write_block(image_fd, data_block, data);
        remaining -= requested;
        logical_block++;
    }
    if (inode.blocks[MINIRV_FS_DIRECT_BLOCKS] != 0U)
    {
        write_block(
            image_fd,
            inode.blocks[MINIRV_FS_DIRECT_BLOCKS],
            indirect_entries);
    }
    if (close(host_fd) < 0)
    {
        fatal_errno("close input file");
    }
    write_disk_inode(image_fd, superblock, inode_number, &inode);
    add_root_directory_entry(
        image_fd, superblock, directory_entry, inode_number, target_name);
}

static void parse_program_specification(
    const char *specification,
    char target_name[MINIRV_FS_NAME_MAX + 1U],
    const char **host_path)
{
    const char *separator;
    const char *cursor;
    usize length;

    separator = strchr(specification, '=');
    if (separator == NULL || specification[0] != '/' ||
        separator[1] == '\0')
    {
        fatal("input file must use /name=host-path syntax");
    }
    length = (usize)(separator - specification - 1);
    if (length == 0U || length > MINIRV_FS_NAME_MAX)
    {
        fatal("input target name is invalid");
    }
    for (cursor = specification + 1; cursor < separator; cursor++)
    {
        if (*cursor == '/')
        {
            fatal("input targets must be in the root directory");
        }
    }
    memset(target_name, 0, MINIRV_FS_NAME_MAX + 1U);
    memcpy(target_name, specification + 1, length);
    if (
        strcmp(target_name, ".") == 0 ||
        strcmp(target_name, "..") == 0)
    {
        fatal("input target name is reserved");
    }
    *host_path = separator + 1;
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
     * 后面：journal 区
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

    superblock.journal_start =
        superblock.bitmap_start +
        superblock.bitmap_blocks;

    superblock.journal_blocks =
        MINIRV_FS_JOURNAL_BLOCKS;

    data_start =
        superblock.journal_start +
        superblock.journal_blocks;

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
    const struct minirv_superblock *superblock,
    u32 allocated_through)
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
    for (block_number = 0; block_number < allocated_through; block_number++)
    {
        bitmap_mark_used(
            bitmap,
            block_number);
    }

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
        O_CREAT | O_TRUNC | O_RDWR | MINIRV_OPEN_BINARY,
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

    if (file_resize(image_fd, image_size) < 0)
    {
        close(image_fd);
        fatal_errno("resize image");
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
        "  journal start  : %u\n",
        superblock->journal_start);
    printf(
        "  journal blocks : %u\n",
        superblock->journal_blocks);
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
    char target_name[MINIRV_FS_NAME_MAX + 1U];
    char previous_name[MINIRV_FS_NAME_MAX + 1U];
    const char *host_path;
    const char *ignored_host_path;
    u32 next_block;
    u32 program_index;
    u32 previous_index;

    if (argc < 3)
    {
        fprintf(
            stderr,
            "usage: %s <image-path> <total-blocks> "
            "[/target=host-file ...]\n",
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

    if ((u32)(argc - 3) >
        MINIRV_FS_BLOCK_SIZE / sizeof(struct minirv_dir_entry) - 2U)
    {
        close(image_fd);
        fatal("too many root directory input files");
    }
    next_block = superblock.data_start + 1U;
    for (program_index = 0U;
         program_index < (u32)(argc - 3);
         program_index++)
    {
        parse_program_specification(
            argv[program_index + 3U], target_name, &host_path);
        for (previous_index = 0U;
             previous_index < program_index;
             previous_index++)
        {
            parse_program_specification(
                argv[previous_index + 3U],
                previous_name,
                &ignored_host_path);
            if (strcmp(target_name, previous_name) == 0)
            {
                close(image_fd);
                fatal("duplicate input target name");
            }
        }
        if (program_index + 2U >= superblock.inode_count)
        {
            close(image_fd);
            fatal("filesystem image has no free inode for input file");
        }
        install_regular_file(
            image_fd,
            &superblock,
            host_path,
            target_name,
            program_index + 2U,
            program_index + 2U,
            &next_block);
    }

    initialize_bitmap(
        image_fd,
        &superblock,
        next_block);

    if (file_sync(image_fd) < 0)
    {
        close(image_fd);
        fatal_errno("sync image");
    }

    if (close(image_fd) < 0)
    {
        fatal_errno("close");
    }

    print_layout(&superblock);

    return EXIT_SUCCESS;
}
