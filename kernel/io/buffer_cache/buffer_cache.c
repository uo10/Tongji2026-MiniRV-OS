#include "../../include/api/core/sync.h"
#include "../../include/api/io/storage.h"
#include "../../include/base/error.h"
#include "../../include/base/types.h"
#include "buffer_cache_internal.h"

/*
 * 全局 Block Cache。
 */
static struct minirv_buffer_cache_state
    buffer_cache;

/* 指针必须准确指向固定缓存池中的某一个元素。 */
static i32 buffer_pointer_is_valid(
    const struct minirv_buffer *buffer)
{
    u32 index;

    if (buffer == 0)
    {
        return 0;
    }

    for (index = 0U;
         index < MINIRV_BUFFER_CACHE_COUNT;
         index++)
    {
        if (buffer == &buffer_cache.buffers[index])
        {
            return 1;
        }
    }

    return 0;
}

/*
 * 清零内存。
 *
 * 如果项目已经有 memset 或 memory_set，
 * 请删除本函数并使用项目已有实现。
 */
static void buffer_zero_memory(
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
 * 从当前 LRU 链表中移除一个节点。
 *
 * 调用者必须持有 buffer_cache.lock。
 */
static void lru_remove(
    struct minirv_buffer *buffer)
{
    buffer->previous->next =
        buffer->next;

    buffer->next->previous =
        buffer->previous;

    buffer->previous = 0;
    buffer->next = 0;
}

/*
 * 将节点插入 LRU 链表头部。
 *
 * 调用者必须持有 buffer_cache.lock。
 */
static void lru_insert_front(
    struct minirv_buffer *buffer)
{
    buffer->next =
        buffer_cache.head.next;

    buffer->previous =
        &buffer_cache.head;

    buffer_cache.head.next->previous =
        buffer;

    buffer_cache.head.next =
        buffer;
}

/*
 * 在缓存中查找指定磁盘块。
 *
 * 调用者必须持有 buffer_cache.lock。
 */
static struct minirv_buffer *
find_cached_buffer(u32 block_number)
{
    u32 index;
    struct minirv_buffer *current;

    /*
     * 不能只遍历 LRU 链表：正在执行 I/O 的 buffer 会暂时离开链表，
     * 但它仍然占有 block_number 的唯一绑定。
     */
    for (index = 0U;
         index < MINIRV_BUFFER_CACHE_COUNT;
         index++)
    {
        current = &buffer_cache.buffers[index];

        if (
            current->bound != 0 &&
            current->block_number ==
                block_number)
        {
            return current;
        }
    }

    return 0;
}

/*
 * 从 LRU 尾部选择一个可淘汰缓存块。
 *
 * 只有：
 *
 * reference_count == 0
 * busy == 0
 *
 * 的缓存块才能被复用。
 *
 * 调用者必须持有 buffer_cache.lock。
 */
static struct minirv_buffer *
select_victim_buffer(void)
{
    struct minirv_buffer *current;

    current = buffer_cache.head.previous;

    while (current != &buffer_cache.head)
    {
        if (
            current->reference_count == 0U &&
            current->busy == 0 &&
            current->pin_count == 0U)
        {
            return current;
        }

        current = current->previous;
    }

    return 0;
}

/*
 * 初始化 Block Cache。
 */
i32 buffer_cache_system_init(void)
{
    u32 index;
    struct minirv_buffer *buffer;

    buffer_zero_memory(
        &buffer_cache,
        sizeof(buffer_cache));

    spinlock_init(
        &buffer_cache.lock,
        "buffer-cache");

    /*
     * 初始化 LRU 哨兵节点。
     */
    buffer_cache.head.previous =
        &buffer_cache.head;

    buffer_cache.head.next =
        &buffer_cache.head;

    /*
     * 将所有缓存块插入 LRU 链表。
     *
     * 初始时所有缓存块：
     * valid = 0
     * dirty = 0
     * busy = 0
     * reference_count = 0
     */
    for (
        index = 0;
        index < MINIRV_BUFFER_CACHE_COUNT;
        index++)
    {
        buffer =
            &buffer_cache.buffers[index];

        buffer_zero_memory(
            buffer,
            sizeof(*buffer));

        /*
         * 依次插入链表头。
         */
        lru_insert_front(buffer);
    }

    buffer_cache.initialized = 1;

    return MINIRV_OK;
}

/*
 * 获取一个磁盘块。
 */
struct minirv_buffer *buffer_read(
    u32 block_number)
{
    struct minirv_buffer *buffer;
    i32 old_dirty;
    u32 old_block_number;
    i32 result;

    if (buffer_cache.initialized == 0)
    {
        return 0;
    }

    spinlock_acquire(
        &buffer_cache.lock);

    /*
     * 第一阶段：先检查是否命中。
     */
    buffer =
        find_cached_buffer(
            block_number);

    if (buffer != 0)
    {
        /*
         * 当前缓存块正在被使用。
         *
         * 由于尚未接入 sleep/wakeup，
         * 第一阶段直接返回失败。
         */
        if (buffer->busy != 0)
        {
            spinlock_release(
                &buffer_cache.lock);

            return 0;
        }

        /* bound 但尚未 valid 表示另一个调用者正在加载。 */
        if (buffer->valid == 0)
        {
            spinlock_release(
                &buffer_cache.lock);

            return 0;
        }

        buffer->busy = 1;
        buffer->reference_count = 1U;

        /*
         * 命中后移动到 LRU 头部。
         */
        lru_remove(buffer);
        lru_insert_front(buffer);

        spinlock_release(
            &buffer_cache.lock);

        return buffer;
    }

    /*
     * 未命中，选择可淘汰缓存块。
     */
    buffer =
        select_victim_buffer();

    if (buffer == 0)
    {
        spinlock_release(
            &buffer_cache.lock);

        return 0;
    }

    /*
     * 先保存旧缓存信息。
     *
     * 如果旧缓存 dirty，需要先写回。
     */
    old_dirty =
        buffer->bound != 0 &&
        buffer->valid != 0 &&
        buffer->dirty != 0;

    old_block_number =
        buffer->block_number;

    /*
     * 将缓存块标记为 busy，
     * 防止在磁盘 I/O 期间被其他调用者复用。
     */
    buffer->busy = 1;
    buffer->reference_count = 1U;

    /*
     * 暂时从 LRU 链表移除。
     */
    lru_remove(buffer);

    /*
     * 无需回写时，在锁内立即建立目标块绑定。这样即使磁盘读取尚未
     * 完成，其他调用者也只能看到同一个 busy buffer。
     */
    if (old_dirty == 0)
    {
        buffer->block_number = block_number;
        buffer->bound = 1;
        buffer->valid = 0;
        buffer->dirty = 0;
    }

    spinlock_release(
        &buffer_cache.lock);

    /*
     * 如果被淘汰的缓存块是 dirty，
     * 先写回原磁盘块。
     */
    if (old_dirty != 0)
    {
        result = block_device_write(
            old_block_number,
            buffer->data);

        if (result < 0)
        {
            spinlock_acquire(
                &buffer_cache.lock);

            /*
             * 写回失败，恢复缓存状态。
             */
            buffer->busy = 0;
            buffer->reference_count = 0U;

            lru_insert_front(buffer);

            spinlock_release(
                &buffer_cache.lock);

            return 0;
        }

        spinlock_acquire(
            &buffer_cache.lock);

        buffer->dirty = 0;

        /*
         * 回写期间另一个调用者可能已经绑定目标块。重新检查后再切换
         * 绑定，保证同一 block_number 始终最多对应一个 buffer。
         */
        {
            struct minirv_buffer *existing;

            existing = find_cached_buffer(block_number);

            if (existing != 0 && existing != buffer)
            {
                buffer->busy = 0;
                buffer->reference_count = 0U;
                lru_insert_front(buffer);

                if (existing->busy == 0 && existing->valid != 0)
                {
                    existing->busy = 1;
                    existing->reference_count = 1U;
                    lru_remove(existing);
                    lru_insert_front(existing);
                }
                else
                {
                    existing = 0;
                }

                spinlock_release(
                    &buffer_cache.lock);

                return existing;
            }
        }

        buffer->block_number = block_number;
        buffer->bound = 1;
        buffer->valid = 0;

        spinlock_release(
            &buffer_cache.lock);
    }

    /*
     * 从磁盘读取目标块。
     */
    result = block_device_read(
        block_number,
        buffer->data);

    spinlock_acquire(
        &buffer_cache.lock);

    if (result < 0)
    {
        /*
         * 读磁盘失败，缓存块重新变为空闲无效块。
         */
        buffer->valid = 0;
        buffer->bound = 0;
        buffer->dirty = 0;
        buffer->busy = 0;
        buffer->reference_count = 0U;
        buffer->block_number = 0U;

        lru_insert_front(buffer);

        spinlock_release(
            &buffer_cache.lock);

        return 0;
    }

    /*
     * 成功读取目标块。
     */
    buffer->block_number =
        block_number;

    buffer->bound = 1;
    buffer->valid = 1;
    buffer->dirty = 0;

    /*
     * 保持：
     * busy = 1
     * reference_count = 1
     *
     * 调用者使用结束后必须调用 buffer_release。
     */
    lru_insert_front(buffer);

    spinlock_release(
        &buffer_cache.lock);

    return buffer;
}

/*
 * 标记缓存块为 dirty。
 */
i32 buffer_mark_dirty(
    struct minirv_buffer *buffer)
{
    if (buffer_pointer_is_valid(buffer) == 0)
    {
        return MINIRV_EINVAL;
    }

    spinlock_acquire(
        &buffer_cache.lock);

    /*
     * 只有被当前调用者持有的有效缓存块
     * 才允许标记 dirty。
     */
    if (
        buffer->bound == 0 ||
        buffer->valid == 0)
    {
        spinlock_release(
            &buffer_cache.lock);

        return MINIRV_EINVAL;
    }

    if (
        buffer->busy != 1 ||
        buffer->reference_count != 1U)
    {
        spinlock_release(
            &buffer_cache.lock);

        return MINIRV_EBUSY;
    }

    buffer->dirty = 1;

    spinlock_release(
        &buffer_cache.lock);

    return MINIRV_OK;
}

/*
 * 立即将一个缓存块写回磁盘。
 */
i32 buffer_write(
    struct minirv_buffer *buffer)
{
    u32 block_number;
    i32 result;

    if (buffer_pointer_is_valid(buffer) == 0)
    {
        return MINIRV_EINVAL;
    }

    spinlock_acquire(
        &buffer_cache.lock);

    if (
        buffer->bound == 0 ||
        buffer->valid == 0)
    {
        spinlock_release(
            &buffer_cache.lock);

        return MINIRV_EINVAL;
    }

    if (
        buffer->busy != 1 ||
        buffer->reference_count != 1U)
    {
        spinlock_release(
            &buffer_cache.lock);

        return MINIRV_EBUSY;
    }

    if (buffer->pin_count != 0U)
    {
        spinlock_release(&buffer_cache.lock);
        return MINIRV_EBUSY;
    }

    block_number =
        buffer->block_number;

    /*
     * 保持 busy 状态，释放全局缓存锁后进行 I/O。
     *
     * busy 会阻止其他调用者复用该缓存块。
     */
    spinlock_release(
        &buffer_cache.lock);

    result = block_device_write(
        block_number,
        buffer->data);

    spinlock_acquire(
        &buffer_cache.lock);

    if (result == 0)
    {
        buffer->dirty = 0;
    }

    spinlock_release(
        &buffer_cache.lock);

    if (result < 0)
    {
        return result;
    }

    return MINIRV_OK;
}

/* 日志提交阶段唯一允许的 pinned home-block 写回入口。 */
i32 buffer_write_pinned(struct minirv_buffer *buffer)
{
    u32 block_number;
    i32 result;

    if (buffer_pointer_is_valid(buffer) == 0)
    {
        return MINIRV_EINVAL;
    }

    spinlock_acquire(&buffer_cache.lock);
    if (
        buffer->bound == 0 ||
        buffer->valid == 0 ||
        buffer->busy != 1 ||
        buffer->reference_count != 1U ||
        buffer->pin_count == 0U)
    {
        spinlock_release(&buffer_cache.lock);
        return MINIRV_EBUSY;
    }
    block_number = buffer->block_number;
    spinlock_release(&buffer_cache.lock);

    result = block_device_write(block_number, buffer->data);

    spinlock_acquire(&buffer_cache.lock);
    if (result == MINIRV_OK)
    {
        buffer->dirty = 0;
    }
    spinlock_release(&buffer_cache.lock);
    return result;
}

i32 buffer_pin(struct minirv_buffer *buffer)
{
    if (buffer_pointer_is_valid(buffer) == 0)
    {
        return MINIRV_EINVAL;
    }
    spinlock_acquire(&buffer_cache.lock);
    if (
        buffer->bound == 0 ||
        buffer->valid == 0 ||
        buffer->busy != 1 ||
        buffer->reference_count != 1U)
    {
        spinlock_release(&buffer_cache.lock);
        return MINIRV_EBUSY;
    }
    buffer->pin_count++;
    spinlock_release(&buffer_cache.lock);
    return MINIRV_OK;
}

i32 buffer_unpin(struct minirv_buffer *buffer)
{
    if (buffer_pointer_is_valid(buffer) == 0)
    {
        return MINIRV_EINVAL;
    }
    spinlock_acquire(&buffer_cache.lock);
    if (buffer->pin_count == 0U)
    {
        spinlock_release(&buffer_cache.lock);
        return MINIRV_EINVAL;
    }
    buffer->pin_count--;
    spinlock_release(&buffer_cache.lock);
    return MINIRV_OK;
}

i32 buffer_clear_dirty(struct minirv_buffer *buffer)
{
    if (buffer_pointer_is_valid(buffer) == 0)
    {
        return MINIRV_EINVAL;
    }
    spinlock_acquire(&buffer_cache.lock);
    if (
        buffer->bound == 0 ||
        buffer->valid == 0 ||
        buffer->busy != 1 ||
        buffer->reference_count != 1U)
    {
        spinlock_release(&buffer_cache.lock);
        return MINIRV_EBUSY;
    }
    buffer->dirty = 0;
    spinlock_release(&buffer_cache.lock);
    return MINIRV_OK;
}

/*
 * 释放缓存块。
 */
void buffer_release(
    struct minirv_buffer *buffer)
{
    if (buffer_pointer_is_valid(buffer) == 0)
    {
        return;
    }

    spinlock_acquire(
        &buffer_cache.lock);

    if (
        buffer->busy != 1 ||
        buffer->reference_count != 1U)
    {
        spinlock_release(
            &buffer_cache.lock);

        return;
    }

    buffer->reference_count = 0U;

    /*
     * 第一阶段采用独占 busy。
     *
     * 调用者释放后，该缓存块重新允许被获取。
     */
    buffer->busy = 0;

    /*
     * reference_count 降为 0 时，
     * 将缓存块移动到 LRU 头部。
     */
    lru_remove(buffer);
    lru_insert_front(buffer);

    spinlock_release(
        &buffer_cache.lock);
}

/*
 * 将全部 dirty 缓存写回磁盘。
 */
i32 buffer_cache_flush(void)
{
    u32 index;
    struct minirv_buffer *buffer;
    u32 block_number;
    i32 result;
    i32 final_result;

    if (buffer_cache.initialized == 0)
    {
        return MINIRV_EAGAIN;
    }

    final_result = MINIRV_OK;

    for (
        index = 0;
        index < MINIRV_BUFFER_CACHE_COUNT;
        index++)
    {
        buffer =
            &buffer_cache.buffers[index];

        spinlock_acquire(
            &buffer_cache.lock);

        /*
         * busy 缓存不能由 flush 强行写回，
         * 因为调用者可能正在修改 data。
         */
        if (
            buffer->bound == 0 ||
            buffer->valid == 0 ||
            buffer->dirty == 0)
        {
            spinlock_release(
                &buffer_cache.lock);

            continue;
        }

        if (buffer->pin_count != 0U)
        {
            if (final_result == MINIRV_OK)
            {
                final_result = MINIRV_EBUSY;
            }
            spinlock_release(&buffer_cache.lock);
            continue;
        }

        if (buffer->busy != 0)
        {
            if (final_result == MINIRV_OK)
            {
                final_result = MINIRV_EBUSY;
            }

            spinlock_release(
                &buffer_cache.lock);

            continue;
        }

        buffer->busy = 1;
        buffer->reference_count = 1U;
        block_number =
            buffer->block_number;

        spinlock_release(
            &buffer_cache.lock);

        result = block_device_write(
            block_number,
            buffer->data);

        spinlock_acquire(
            &buffer_cache.lock);

        if (result == 0)
        {
            buffer->dirty = 0;
        }
        else
        {
            final_result = result;
        }

        buffer->busy = 0;
        buffer->reference_count = 0U;

        spinlock_release(
            &buffer_cache.lock);
    }

    /* 成功意味着返回时缓存中已经没有任何脏块。 */
    spinlock_acquire(
        &buffer_cache.lock);

    for (index = 0U;
         index < MINIRV_BUFFER_CACHE_COUNT;
         index++)
    {
        buffer = &buffer_cache.buffers[index];

        if (
            buffer->bound != 0 &&
            buffer->valid != 0 &&
            buffer->dirty != 0)
        {
            if (final_result == MINIRV_OK)
            {
                final_result =
                    buffer->busy != 0
                        ? MINIRV_EBUSY
                        : MINIRV_EIO;
            }

            break;
        }
    }

    spinlock_release(
        &buffer_cache.lock);

    return final_result;
}
