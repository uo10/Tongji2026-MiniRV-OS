#ifndef MINIRV_IO_STORAGE_H
#define MINIRV_IO_STORAGE_H

#include "../../base/constants.h"
#include "../../base/types.h"

i32 block_device_system_init(void);

/* 初始化完成前返回 0，否则返回根块设备的文件系统块数。 */
u64 block_device_capacity_blocks(void);

/*
 * 同步读写一个 MINIRV_BLOCK_SIZE 字节的块。
 * 成功返回 0，失败返回负错误码。
 */
i32 block_device_read(
    u32 block_number,
    void *destination);

i32 block_device_write(
    u32 block_number,
    const void *source);

i32 buffer_cache_system_init(void);

i32 filesystem_init_early(void);
i32 filesystem_init_late(void);

#endif
