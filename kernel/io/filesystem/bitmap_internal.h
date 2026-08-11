#ifndef MINIRV_BITMAP_INTERNAL_H
#define MINIRV_BITMAP_INTERNAL_H

#include "../../include/base/types.h"
#include "fs_format.h"

#define MINIRV_BITMAP_BITS_PER_BLOCK \
    (MINIRV_FS_BLOCK_SIZE * 8U)

/*
 * Bitmap状态
 */
struct minirv_bitmap_state
{

    /*
     * bitmap是否已经初始化
     */
    i32 initialized;

    /*
     * bitmap起始磁盘块
     */
    u32 start_block;

    /*
     * bitmap占用块数量
     */
    u32 block_count;

    /* 数据区范围以及镜像绝对块数。 */
    u32 data_start;
    u32 data_blocks;
    u32 total_blocks;
};

i32 bitmap_init(void);
i32 bitmap_alloc(u32 *block_number);
i32 bitmap_free(u32 block_number);
i32 bitmap_test(u32 block_number);
i32 bitmap_flush(void);

#endif
