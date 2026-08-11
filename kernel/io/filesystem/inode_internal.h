#ifndef MINIRV_INODE_INTERNAL_H
#define MINIRV_INODE_INTERNAL_H

#include "../../include/api/core/sync.h"
#include "../../include/base/types.h"
#include "fs_format.h"

#define MINIRV_INODE_CACHE_COUNT 32U
#define MINIRV_FS_INDIRECT_BLOCKS \
    (MINIRV_FS_BLOCK_SIZE / (u32)sizeof(u32))
#define MINIRV_FS_MAX_FILE_BLOCKS \
    (MINIRV_FS_DIRECT_BLOCKS + MINIRV_FS_INDIRECT_BLOCKS)
#define MINIRV_FS_MAX_FILE_SIZE \
    ((u64)MINIRV_FS_MAX_FILE_BLOCKS * (u64)MINIRV_FS_BLOCK_SIZE)

/*
 * B 私有的内存 inode。磁盘中只保存 minirv_disk_inode 的字段。
 * 调用方持有引用后才能保存该指针；数据字段只能在 lock 下访问。
 */
struct minirv_inode
{
    u32 number;
    u32 reference_count;
    i32 valid;
    i32 metadata_dirty;
    struct sleeplock lock;

    u16 type;
    u16 major;
    u16 minor;
    u16 link_count;
    u32 size;
    u32 blocks[MINIRV_FS_BLOCK_POINTERS];
};

i32 inode_system_init(void);

i32 inode_get(
    u32 inode_number,
    struct minirv_inode **result);

i32 inode_duplicate(struct minirv_inode *inode);
i32 inode_put(struct minirv_inode *inode);
i32 inode_reference_count_is(
    struct minirv_inode *inode,
    u32 expected);

i32 inode_allocate(
    u16 type,
    struct minirv_inode **result);

i32 inode_lock(struct minirv_inode *inode);
void inode_unlock(struct minirv_inode *inode);
i32 inode_sync(struct minirv_inode *inode);

isize inode_read(
    struct minirv_inode *inode,
    void *destination,
    usize length,
    u64 offset);

isize inode_write(
    struct minirv_inode *inode,
    const void *source,
    usize length,
    u64 offset);

i32 inode_truncate(struct minirv_inode *inode);
i32 inode_free(struct minirv_inode *inode);

#endif
