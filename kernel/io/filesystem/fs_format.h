#ifndef MINIRV_FS_FORMAT_H
#define MINIRV_FS_FORMAT_H

#include "../../include/base/constants.h"
#include "../../include/base/types.h"

/*
 * MiniRV-OS 文件系统魔数。
 *
 * 数值 0x4D525646 对应：
 * M R V F
 *
 * 磁盘采用小端编码，因此实际四个字节为 46 56 52 4D。
 * 内核应按小端 u32 读取后再比较该数值。
 *
 * 内核读取超级块后，通过该字段判断当前磁盘
 * 是否是 MiniRV-OS 支持的文件系统。
 */
#define MINIRV_FS_MAGIC 0x4D525646U

/* 当前冻结的磁盘格式版本。 */
#define MINIRV_FS_FORMAT_VERSION 2U

/*
 * 每个磁盘块的大小。
 *
 * 第一版固定为 1024 字节。
 * 后续 Buffer Cache、VirtIO 和文件系统都必须使用相同值。
 */
#define MINIRV_FS_BLOCK_SIZE 1024U

/* 磁盘中的所有多字节整数均使用小端编码。 */
#define MINIRV_FS_DISK_LITTLE_ENDIAN 1U

/*
 * 文件系统中的根 inode 编号。
 *
 * inode 0 保留不用；
 * inode 1 表示根目录。
 */
#define MINIRV_FS_ROOT_INODE 1U

/*
 * 第一版文件系统支持的 inode 总数。
 */
#define MINIRV_FS_INODE_COUNT 200U

/*
 * 文件名最大长度。
 *
 * 目录项中的文件名使用固定长度数组，
 * 不保证一定以 '\0' 结尾。
 */
#define MINIRV_FS_NAME_MAX 28U

/*
 * 每个 inode 中直接数据块的数量。
 */
#define MINIRV_FS_DIRECT_BLOCKS 12U

/* 固定物理重做日志：一个头块和十二个 payload 块。 */
#define MINIRV_FS_JOURNAL_MAX_ENTRIES 12U
#define MINIRV_FS_JOURNAL_BLOCKS \
    (1U + MINIRV_FS_JOURNAL_MAX_ENTRIES)

/*
 * 每个 inode 中地址项总数。
 *
 * 前 12 个是直接块；
 * 最后 1 个预留为一级间接块。
 */
#define MINIRV_FS_BLOCK_POINTERS \
    (MINIRV_FS_DIRECT_BLOCKS + 1U)

/*
 * 向上整除。
 *
 * 例如：
 * DIV_ROUND_UP(201, 10) == 21
 */
#define MINIRV_DIV_ROUND_UP(value, divisor) \
    ((value) / (divisor) + (((value) % (divisor)) != 0U))

/*
 * inode 类型。
 *
 * 这些值会直接写入磁盘，
 * 后续不能随意修改编号。
 */
enum minirv_inode_type
{
    MINIRV_INODE_FREE = 0,
    MINIRV_INODE_DIRECTORY = 1,
    MINIRV_INODE_FILE = 2,
    MINIRV_INODE_DEVICE = 3
};

/*
 * 超级块。
 *
 * 超级块固定写入 Block 1。
 *
 * 注意：
 * 该结构会直接写入磁盘，因此只能使用固定宽度整数，
 * 不能使用指针、usize 或平台相关结构。
 */
struct minirv_superblock
{
    /*
     * 文件系统魔数。
     */
    u32 magic;

    /* MINIRV_FS_FORMAT_VERSION。 */
    u32 format_version;

    /*
     * 整个 fs.img 的总块数。
     */
    u32 total_blocks;

    /*
     * 每个磁盘块的字节数。
     */
    u32 block_size;

    /*
     * inode 总数。
     */
    u32 inode_count;

    /*
     * inode 区起始块号。
     */
    u32 inode_start;

    /*
     * inode 区占用的块数。
     */
    u32 inode_blocks;

    /*
     * bitmap 区起始块号。
     */
    u32 bitmap_start;

    /*
     * bitmap 区占用的块数。
     */
    u32 bitmap_blocks;

    /*
     * journal 区起始块号和总块数。
     * 第一个块是提交头，其余块保存完整的重做块镜像。
     */
    u32 journal_start;
    u32 journal_blocks;

    /*
     * 数据区起始块号。
     */
    u32 data_start;

    /*
     * 数据区总块数。
     */
    u32 data_blocks;
};

#define MINIRV_FS_SUPERBLOCK_DISK_SIZE 52U
#define MINIRV_FS_DISK_INODE_SIZE 64U
#define MINIRV_FS_DIR_ENTRY_SIZE 32U

/*
 * 磁盘 inode。
 *
 * 它是持久化到磁盘中的 inode，
 * 后续内核中的内存 inode 不应直接使用该结构保存锁、
 * 引用计数等运行时信息。
 */
struct minirv_disk_inode
{
    /*
     * inode 类型：
     * MINIRV_INODE_DIRECTORY
     * MINIRV_INODE_FILE
     * MINIRV_INODE_DEVICE
     */
    u16 type;

    /*
     * 设备文件使用。
     * 普通文件和目录中保持为 0。
     */
    u16 major;
    u16 minor;

    /*
     * 指向该 inode 的目录项数量。
     */
    u16 link_count;

    /*
     * 文件或目录的字节数。
     */
    u32 size;

    /*
     * 数据块地址。
     *
     * blocks[0..11]：直接块；
     * blocks[12]：预留为一级间接块。
     */
    u32 blocks[MINIRV_FS_BLOCK_POINTERS];
};

/*
 * 目录项。
 *
 * 目录本质上是由多个 dir_entry 组成的普通文件。
 */
struct minirv_dir_entry
{
    /*
     * 该目录项指向的 inode 编号。
     *
     * inode_number == 0 表示空目录项。
     */
    u32 inode_number;

    /*
     * 文件名。
     *
     * 固定占用 MINIRV_FS_NAME_MAX 字节。
     */
    char name[MINIRV_FS_NAME_MAX];
};

/*
 * 编译期检查。
 *
 * 固定结构大小、字段偏移，并保证文件系统块大小与块设备一致。
 */
_Static_assert(
    MINIRV_FS_BLOCK_SIZE == MINIRV_BLOCK_SIZE,
    "filesystem and block device block sizes differ");

_Static_assert(sizeof(u16) == 2U, "u16 must be 16 bits");
_Static_assert(sizeof(u32) == 4U, "u32 must be 32 bits");

_Static_assert(
    sizeof(struct minirv_superblock) == MINIRV_FS_SUPERBLOCK_DISK_SIZE,
    "unexpected superblock disk layout");

_Static_assert(
    sizeof(struct minirv_disk_inode) == MINIRV_FS_DISK_INODE_SIZE,
    "unexpected disk inode layout");

_Static_assert(
    sizeof(struct minirv_dir_entry) == MINIRV_FS_DIR_ENTRY_SIZE,
    "unexpected directory entry layout");

_Static_assert(
    __builtin_offsetof(struct minirv_superblock, magic) == 0U &&
        __builtin_offsetof(struct minirv_superblock, format_version) == 4U &&
        __builtin_offsetof(struct minirv_superblock, total_blocks) == 8U &&
        __builtin_offsetof(struct minirv_superblock, journal_start) == 36U &&
        __builtin_offsetof(struct minirv_superblock, data_blocks) == 48U,
    "unexpected superblock field offsets");

_Static_assert(
    __builtin_offsetof(struct minirv_disk_inode, type) == 0U &&
        __builtin_offsetof(struct minirv_disk_inode, link_count) == 6U &&
        __builtin_offsetof(struct minirv_disk_inode, size) == 8U &&
        __builtin_offsetof(struct minirv_disk_inode, blocks) == 12U,
    "unexpected disk inode field offsets");

_Static_assert(
    __builtin_offsetof(struct minirv_dir_entry, inode_number) == 0U &&
        __builtin_offsetof(struct minirv_dir_entry, name) == 4U,
    "unexpected directory entry field offsets");

#endif
