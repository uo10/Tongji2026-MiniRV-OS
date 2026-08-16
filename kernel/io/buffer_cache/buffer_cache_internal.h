#ifndef MINIRV_IO_BUFFER_CACHE_INTERNAL_H
#define MINIRV_IO_BUFFER_CACHE_INTERNAL_H

#include "../../include/api/core/sync.h"
#include "../../include/api/io/storage.h"
#include "../../include/base/types.h"
#include "../filesystem/fs_format.h"

/* 固定缓存 16 个文件系统块。 */
#define MINIRV_BUFFER_CACHE_COUNT 16U

/*
 * Buffer Cache 的内部缓存块。
 *
 * 该结构只供 B 的 buffer_cache 与 filesystem 实现使用，不属于 A/B
 * 公共契约。公共初始化入口仍由 storage.h 声明。
 */
struct minirv_buffer
{
    u32 block_number;
    /* 已绑定 block_number；加载期间也保持绑定，防止重复缓存。 */
    i32 bound;
    i32 valid;
    i32 dirty;
    i32 busy;
    /* 活跃日志事务固定该块，提交前禁止淘汰或普通写回。 */
    u32 pin_count;
    /* 独占模型下只能为 0 或 1，并始终与 busy 保持一致。 */
    u32 reference_count;
    struct minirv_buffer *previous;
    struct minirv_buffer *next;
    u8 data[MINIRV_FS_BLOCK_SIZE];
};

/*
 * Block Cache 全局状态。
 */
struct minirv_buffer_cache_state
{
    /*
     * 保护缓存元数据和 LRU 链表。
     *
     * 第一阶段 VirtIO 使用 polling，
     * 因此暂时允许在部分同步操作中持有该锁。
     */
    struct spinlock lock;

    /*
     * 固定数量缓存块。
     */
    struct minirv_buffer
        buffers[MINIRV_BUFFER_CACHE_COUNT];

    /*
     * LRU 双向循环链表的哨兵节点。
     *
     * head.next：
     *   最近释放、最可能再次使用的缓存块。
     *
     * head.previous：
     *   最久未使用的缓存块，优先作为淘汰对象。
     */
    struct minirv_buffer head;

    /*
     * 是否已经初始化。
     */
    i32 initialized;
};

struct minirv_buffer *buffer_read(u32 block_number);
i32 buffer_mark_dirty(struct minirv_buffer *buffer);
i32 buffer_write(struct minirv_buffer *buffer);
i32 buffer_write_pinned(struct minirv_buffer *buffer);
i32 buffer_pin(struct minirv_buffer *buffer);
i32 buffer_unpin(struct minirv_buffer *buffer);
i32 buffer_clear_dirty(struct minirv_buffer *buffer);
void buffer_release(struct minirv_buffer *buffer);
i32 buffer_cache_flush(void);

#endif
