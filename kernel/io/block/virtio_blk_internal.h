#ifndef MINIRV_VIRTIO_BLK_INTERNAL_H
#define MINIRV_VIRTIO_BLK_INTERNAL_H

#include "../../include/base/types.h"
#include "../filesystem/fs_format.h"

/*
 * QEMU RISC-V virt 机器上的第一个 VirtIO MMIO 设备地址。
 */
#define MINIRV_VIRTIO0_BASE 0x10001000UL

/*
 * VirtIO MMIO legacy 寄存器偏移。
 */
#define VIRTIO_MMIO_MAGIC_VALUE 0x000U
#define VIRTIO_MMIO_VERSION 0x004U
#define VIRTIO_MMIO_DEVICE_ID 0x008U
#define VIRTIO_MMIO_VENDOR_ID 0x00cU
#define VIRTIO_MMIO_DEVICE_FEATURES 0x010U
#define VIRTIO_MMIO_DRIVER_FEATURES 0x020U
#define VIRTIO_MMIO_GUEST_PAGE_SIZE 0x028U
#define VIRTIO_MMIO_QUEUE_SEL 0x030U
#define VIRTIO_MMIO_QUEUE_NUM_MAX 0x034U
#define VIRTIO_MMIO_QUEUE_NUM 0x038U
#define VIRTIO_MMIO_QUEUE_ALIGN 0x03cU
#define VIRTIO_MMIO_QUEUE_PFN 0x040U
#define VIRTIO_MMIO_QUEUE_NOTIFY 0x050U
#define VIRTIO_MMIO_INTERRUPT_STATUS 0x060U
#define VIRTIO_MMIO_INTERRUPT_ACK 0x064U
#define VIRTIO_MMIO_STATUS 0x070U
#define VIRTIO_MMIO_CONFIG_CAPACITY_LOW 0x100U
#define VIRTIO_MMIO_CONFIG_CAPACITY_HIGH 0x104U

/*
 * VirtIO MMIO 固定值。
 */
#define VIRTIO_MAGIC_VALUE 0x74726976U
#define VIRTIO_LEGACY_VERSION 1U
#define VIRTIO_BLOCK_DEVICE_ID 2U

/*
 * 设备状态位。
 */
#define VIRTIO_STATUS_ACKNOWLEDGE 1U
#define VIRTIO_STATUS_DRIVER 2U
#define VIRTIO_STATUS_DRIVER_OK 4U
#define VIRTIO_STATUS_FEATURES_OK 8U
#define VIRTIO_STATUS_FAILED 128U

/*
 * Virtqueue 描述符标志。
 */
#define VIRTQ_DESC_F_NEXT 1U
#define VIRTQ_DESC_F_WRITE 2U

/*
 * VirtIO Block 请求类型。
 */
#define VIRTIO_BLK_T_IN 0U
#define VIRTIO_BLK_T_OUT 1U

/*
 * VirtIO 请求完成状态。
 */
#define VIRTIO_BLK_S_OK 0U
#define VIRTIO_BLK_S_IOERR 1U
#define VIRTIO_BLK_S_UNSUPP 2U

/*
 * 第一阶段只使用 8 个描述符。
 *
 * 每个磁盘请求需要：
 * 1 个请求头描述符；
 * 1 个数据描述符；
 * 1 个状态描述符。
 */
#define MINIRV_VIRTIO_QUEUE_SIZE 8U

/*
 * VirtIO legacy 队列使用 4096 字节页。
 */
#define MINIRV_VIRTIO_PAGE_SIZE 4096U
#define MINIRV_VIRTIO_QUEUE_ALIGN 4096U

/*
 * Virtqueue descriptor。
 */
struct minirv_virtq_desc
{
    u64 address;
    u32 length;
    u16 flags;
    u16 next;
};

/*
 * available ring。
 *
 * ring 中保存描述符链首描述符的编号。
 */
struct minirv_virtq_avail
{
    u16 flags;
    u16 index;
    u16 ring[MINIRV_VIRTIO_QUEUE_SIZE];
    u16 used_event;
};

/*
 * used ring 中的单个元素。
 */
struct minirv_virtq_used_element
{
    u32 id;
    u32 length;
};

/*
 * used ring。
 */
struct minirv_virtq_used
{
    u16 flags;
    u16 index;
    struct minirv_virtq_used_element
        ring[MINIRV_VIRTIO_QUEUE_SIZE];
    u16 avail_event;
};

/*
 * VirtIO Block 请求头。
 *
 * sector 的单位固定为 512 字节。
 */
struct minirv_virtio_blk_request_header
{
    u32 type;
    u32 reserved;
    u64 sector;
};

/*
 * legacy queue 的连续内存布局。
 *
 * 描述符表和 available ring 位于前半部分；
 * used ring 必须从 4096 字节边界开始。
 *
 * 这里显式使用 padding，避免普通 C 结构排列不满足设备要求。
 */
struct minirv_virtio_queue_memory
{
    struct minirv_virtq_desc
        descriptors[MINIRV_VIRTIO_QUEUE_SIZE];

    struct minirv_virtq_avail available;

    u8 padding[MINIRV_VIRTIO_PAGE_SIZE - sizeof(struct minirv_virtq_desc) * MINIRV_VIRTIO_QUEUE_SIZE - sizeof(struct minirv_virtq_avail)];

    struct minirv_virtq_used used;
}
__attribute__((aligned(MINIRV_VIRTIO_PAGE_SIZE)));

/*
 * 驱动运行时状态。
 *
 * 第一阶段一次只允许处理一个同步请求。
 */
struct minirv_virtio_block_state
{
    struct minirv_virtio_queue_memory queue;

    struct minirv_virtio_blk_request_header request_header;

    u8 request_status;

    /* 设备容量，单位为 VirtIO Block 的 512 字节 sector。 */
    u64 capacity_sectors;

    /*
     * 记录驱动已经观察到的 used.index。
     */
    u16 last_used_index;

    /*
     * 是否已经成功初始化。
     */
    i32 initialized;
};

_Static_assert(
    MINIRV_FS_BLOCK_SIZE % 512U == 0,
    "filesystem block size must be a multiple of 512 bytes");

_Static_assert(
    sizeof(struct minirv_virtq_desc) == 16U,
    "unexpected VirtIO descriptor size");

_Static_assert(
    sizeof(struct minirv_virtq_used_element) == 8U,
    "unexpected VirtIO used element size");

#endif
