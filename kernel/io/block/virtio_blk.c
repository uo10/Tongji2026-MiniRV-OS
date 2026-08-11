#include "../../include/api/io/storage.h"
#include "../../include/base/error.h"
#include "../../include/base/types.h"
#include "../filesystem/fs_format.h"
#include "virtio_blk_internal.h"

/*
 * VirtIO 驱动全局状态。
 *
 * 第一阶段仅支持单核、单请求同步访问。
 */
static struct minirv_virtio_block_state virtio_block;

/*
 * 编译器内存屏障。
 *
 * 防止编译器将描述符和 available ring 写入
 * 重排到设备通知之后。
 */
static inline void virtio_memory_barrier(void)
{
    __sync_synchronize();
}

/*
 * 返回 MMIO 寄存器地址。
 */
static volatile u32 *virtio_register(u32 offset)
{
    return (volatile u32 *)(MINIRV_VIRTIO0_BASE + offset);
}

/*
 * 读取一个 VirtIO MMIO 寄存器。
 */
static u32 virtio_read_register(u32 offset)
{
    return *virtio_register(offset);
}

/*
 * 写入一个 VirtIO MMIO 寄存器。
 */
static void virtio_write_register(
    u32 offset,
    u32 value)
{
    *virtio_register(offset) = value;
}

/*
 * 把内核虚拟地址转换为设备能够看到的物理地址。
 *
 * 第一阶段假设内核采用物理地址与内核虚拟地址恒等映射。
 *
 * 如果成员 A 的页表不是直接映射，必须将本函数替换为
 * 项目提供的 kernel_virtual_to_physical()。
 */
static u64 virtio_physical_address(
    const void *pointer)
{
    return (u64)pointer;
}

/*
 * 清零一段内存。
 *
 * 如果项目已有 memory_set/memset，请替换为项目已有实现。
 */
static void virtio_zero_memory(
    void *destination,
    usize length)
{
    u8 *bytes;
    usize index;

    bytes = (u8 *)destination;

    for (index = 0; index < length; index++)
    {
        bytes[index] = 0;
    }
}

/*
 * 复制一段内存。
 *
 * 如果项目已有 memory_copy/memcpy，请替换为项目已有实现。
 */
static void virtio_copy_memory(
    void *destination,
    const void *source,
    usize length)
{
    u8 *destination_bytes;
    const u8 *source_bytes;
    usize index;

    destination_bytes = (u8 *)destination;
    source_bytes = (const u8 *)source;

    for (index = 0; index < length; index++)
    {
        destination_bytes[index] =
            source_bytes[index];
    }
}

/*
 * 将文件系统块号转换为 VirtIO 的 512 字节 sector。
 */
static u64 filesystem_block_to_sector(
    u32 block_number)
{
    return (u64)block_number *
           (MINIRV_FS_BLOCK_SIZE /
            512U);
}

/*
 * 读取 VirtIO Block 配置空间中的 64 位容量。
 *
 * legacy MMIO 配置空间通过两个 32 位寄存器暴露容量。重复读取高位，
 * 避免在设备更新配置时组合出撕裂的 64 位值。
 */
static u64 virtio_read_capacity_sectors(void)
{
    u32 high_before;
    u32 high_after;
    u32 low;

    do
    {
        high_before = virtio_read_register(
            VIRTIO_MMIO_CONFIG_CAPACITY_HIGH);
        low = virtio_read_register(
            VIRTIO_MMIO_CONFIG_CAPACITY_LOW);
        high_after = virtio_read_register(
            VIRTIO_MMIO_CONFIG_CAPACITY_HIGH);
    } while (high_before != high_after);

    return ((u64)high_after << 32U) | (u64)low;
}

static u64 sectors_per_filesystem_block(void)
{
    return MINIRV_FS_BLOCK_SIZE / 512U;
}

static i32 virtio_block_number_is_valid(u32 block_number)
{
    u64 capacity_blocks =
        virtio_block.capacity_sectors /
        sectors_per_filesystem_block();

    return (u64)block_number < capacity_blocks;
}

/*
 * 将设备状态标记为失败。
 */
static void virtio_mark_failed(void)
{
    u32 status;

    status = virtio_read_register(
        VIRTIO_MMIO_STATUS);

    status |= VIRTIO_STATUS_FAILED;

    virtio_write_register(
        VIRTIO_MMIO_STATUS,
        status);
}

/*
 * 验证 QEMU 提供的设备是否为预期的 VirtIO Block。
 */
static i32 virtio_validate_device(void)
{
    if (
        virtio_read_register(
            VIRTIO_MMIO_MAGIC_VALUE) != VIRTIO_MAGIC_VALUE)
    {
        return MINIRV_EIO;
    }

    if (
        virtio_read_register(
            VIRTIO_MMIO_VERSION) != VIRTIO_LEGACY_VERSION)
    {
        return MINIRV_EIO;
    }

    if (
        virtio_read_register(
            VIRTIO_MMIO_DEVICE_ID) != VIRTIO_BLOCK_DEVICE_ID)
    {
        return MINIRV_EIO;
    }

    return MINIRV_OK;
}

/*
 * 协商设备 feature。
 *
 * 第一阶段不使用任何可选 feature，所以写入 0。
 *
 * 后续如果需要支持间接描述符、只读设备或其他功能，
 * 再扩展该函数。
 */
static i32 virtio_negotiate_features(void)
{
    u32 status;

    /*
     * 当前阶段读取 feature 仅用于触发合法流程。
     */
    (void)virtio_read_register(
        VIRTIO_MMIO_DEVICE_FEATURES);

    virtio_write_register(
        VIRTIO_MMIO_DRIVER_FEATURES,
        0U);

    status = virtio_read_register(
        VIRTIO_MMIO_STATUS);

    status |= VIRTIO_STATUS_FEATURES_OK;

    virtio_write_register(
        VIRTIO_MMIO_STATUS,
        status);

    status = virtio_read_register(
        VIRTIO_MMIO_STATUS);

    if (
        (status & VIRTIO_STATUS_FEATURES_OK) == 0U)
    {
        return MINIRV_EIO;
    }

    return MINIRV_OK;
}

/*
 * 初始化 queue 0。
 */
static i32 virtio_initialize_queue(void)
{
    u32 maximum_queue_size;
    u64 queue_physical_address;

    virtio_write_register(
        VIRTIO_MMIO_GUEST_PAGE_SIZE,
        MINIRV_VIRTIO_PAGE_SIZE);

    virtio_write_register(
        VIRTIO_MMIO_QUEUE_SEL,
        0U);

    maximum_queue_size =
        virtio_read_register(
            VIRTIO_MMIO_QUEUE_NUM_MAX);

    if (
        maximum_queue_size == 0U ||
        maximum_queue_size <
            MINIRV_VIRTIO_QUEUE_SIZE)
    {
        return MINIRV_EIO;
    }

    virtio_write_register(
        VIRTIO_MMIO_QUEUE_NUM,
        MINIRV_VIRTIO_QUEUE_SIZE);

    virtio_write_register(
        VIRTIO_MMIO_QUEUE_ALIGN,
        MINIRV_VIRTIO_QUEUE_ALIGN);

    virtio_zero_memory(
        &virtio_block.queue,
        sizeof(virtio_block.queue));

    queue_physical_address =
        virtio_physical_address(
            &virtio_block.queue);

    if (
        (
            queue_physical_address %
            MINIRV_VIRTIO_PAGE_SIZE) != 0U)
    {
        return MINIRV_EIO;
    }

    /*
     * Legacy VirtIO 使用 page frame number，
     * 即物理地址除以 4096。
     */
    virtio_write_register(
        VIRTIO_MMIO_QUEUE_PFN,
        (u32)(queue_physical_address /
              MINIRV_VIRTIO_PAGE_SIZE));

    virtio_block.last_used_index = 0;

    return MINIRV_OK;
}

/*
 * 配置三个描述符：
 *
 * descriptor 0：请求头；
 * descriptor 1：数据缓冲区；
 * descriptor 2：设备写回状态。
 */
static void virtio_prepare_descriptors(
    u32 operation,
    void *buffer)
{
    struct minirv_virtq_desc *descriptors;

    descriptors =
        virtio_block.queue.descriptors;

    virtio_block.request_header.type =
        operation;

    virtio_block.request_header.reserved =
        0U;

    virtio_block.request_status =
        0xffU;

    /*
     * 描述符 0：请求头。
     *
     * 设备只读取请求头，因此不设置 WRITE。
     */
    descriptors[0].address =
        virtio_physical_address(
            &virtio_block.request_header);

    descriptors[0].length =
        (u32)sizeof(
            virtio_block.request_header);

    descriptors[0].flags =
        VIRTQ_DESC_F_NEXT;

    descriptors[0].next = 1U;

    /*
     * 描述符 1：文件系统块数据。
     */
    descriptors[1].address =
        virtio_physical_address(buffer);

    descriptors[1].length =
        MINIRV_FS_BLOCK_SIZE;

    descriptors[1].flags =
        VIRTQ_DESC_F_NEXT;

    /*
     * 磁盘读取时，设备向内存写数据，
     * 因此设置 VIRTQ_DESC_F_WRITE。
     *
     * 磁盘写入时，设备从内存读数据，
     * 不设置 WRITE。
     */
    if (operation == VIRTIO_BLK_T_IN)
    {
        descriptors[1].flags |=
            VIRTQ_DESC_F_WRITE;
    }

    descriptors[1].next = 2U;

    /*
     * 描述符 2：状态字节。
     *
     * 状态由设备写入，因此必须设置 WRITE。
     */
    descriptors[2].address =
        virtio_physical_address(
            &virtio_block.request_status);

    descriptors[2].length = 1U;

    descriptors[2].flags =
        VIRTQ_DESC_F_WRITE;

    descriptors[2].next = 0U;
}

/*
 * 提交一个同步请求，并 polling 等待完成。
 */
static i32 virtio_submit_request(
    u32 operation,
    u32 block_number,
    void *buffer)
{
    struct minirv_virtq_avail *available;
    struct minirv_virtq_used *used;
    u16 available_slot;
    u16 expected_used_index;

    if (virtio_block.initialized == 0)
    {
        return MINIRV_EIO;
    }

    if (virtio_block_number_is_valid(block_number) == 0)
    {
        return MINIRV_EINVAL;
    }

    virtio_block.request_header.sector =
        filesystem_block_to_sector(
            block_number);

    virtio_prepare_descriptors(
        operation,
        buffer);

    available =
        &virtio_block.queue.available;

    used =
        &virtio_block.queue.used;

    /*
     * 将描述符链首编号 0 放入 available ring。
     */
    available_slot =
        (u16)(available->index %
              MINIRV_VIRTIO_QUEUE_SIZE);

    available->ring[available_slot] = 0U;

    /*
     * 保证描述符内容先于 available.index 对设备可见。
     */
    virtio_memory_barrier();

    available->index++;

    virtio_memory_barrier();

    expected_used_index =
        (u16)(virtio_block.last_used_index + 1U);

    /*
     * 通知 queue 0。
     */
    virtio_write_register(
        VIRTIO_MMIO_QUEUE_NOTIFY,
        0U);

    /*
     * 第一阶段使用 polling。
     *
     * 后续接入 PLIC、Trap 和 sleep/wakeup 后，
     * 将这里替换为进程睡眠等待中断。
     */
    while (used->index != expected_used_index)
    {
        virtio_memory_barrier();
    }

    virtio_block.last_used_index =
        used->index;

    virtio_memory_barrier();

    if (
        virtio_block.request_status !=
        VIRTIO_BLK_S_OK)
    {
        return MINIRV_EIO;
    }

    return MINIRV_OK;
}

/*
 * 初始化 VirtIO Block。
 */
i32 block_device_system_init(void)
{
    u32 status;

    virtio_zero_memory(
        &virtio_block,
        sizeof(virtio_block));

    /*
     * 重置设备状态。
     */
    virtio_write_register(
        VIRTIO_MMIO_STATUS,
        0U);

    if (virtio_validate_device() < 0)
    {
        virtio_mark_failed();
        return MINIRV_EIO;
    }

    status = VIRTIO_STATUS_ACKNOWLEDGE;

    virtio_write_register(
        VIRTIO_MMIO_STATUS,
        status);

    status |= VIRTIO_STATUS_DRIVER;

    virtio_write_register(
        VIRTIO_MMIO_STATUS,
        status);

    if (virtio_negotiate_features() < 0)
    {
        virtio_mark_failed();
        return MINIRV_EIO;
    }

    if (virtio_initialize_queue() < 0)
    {
        virtio_mark_failed();
        return MINIRV_EIO;
    }

    virtio_block.capacity_sectors =
        virtio_read_capacity_sectors();

    if (
        virtio_block.capacity_sectors <
        sectors_per_filesystem_block())
    {
        virtio_mark_failed();
        return MINIRV_EIO;
    }

    status = virtio_read_register(
        VIRTIO_MMIO_STATUS);

    status |= VIRTIO_STATUS_DRIVER_OK;

    virtio_write_register(
        VIRTIO_MMIO_STATUS,
        status);

    virtio_block.initialized = 1;

    return MINIRV_OK;
}

u64 block_device_capacity_blocks(void)
{
    if (virtio_block.initialized == 0)
    {
        return 0U;
    }

    return virtio_block.capacity_sectors /
           sectors_per_filesystem_block();
}

/*
 * 读取一个文件系统块。
 */
i32 block_device_read(
    u32 block_number,
    void *destination)
{
    if (destination == 0)
    {
        return MINIRV_EINVAL;
    }

    return virtio_submit_request(
        VIRTIO_BLK_T_IN,
        block_number,
        destination);
}

/*
 * 写入一个文件系统块。
 */
i32 block_device_write(
    u32 block_number,
    const void *source)
{
    u8 temporary[MINIRV_FS_BLOCK_SIZE];

    if (source == 0)
    {
        return MINIRV_EINVAL;
    }

    /*
     * virtio_submit_request 接收可写指针，
     * 但写磁盘时设备不会修改数据缓冲区。
     *
     * 为避免直接丢弃 const，这里复制到临时缓冲区。
     * 第一阶段只做功能验证，后续可以重新设计接口。
     */
    virtio_copy_memory(
        temporary,
        source,
        MINIRV_FS_BLOCK_SIZE);

    return virtio_submit_request(
        VIRTIO_BLK_T_OUT,
        block_number,
        temporary);
}
