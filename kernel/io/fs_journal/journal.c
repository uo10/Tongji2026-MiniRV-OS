#include "../../include/api/core/sync.h"
#include "../../include/api/io/storage.h"
#include "../../include/base/error.h"
#include "../../include/base/types.h"
#include "../buffer_cache/buffer_cache_internal.h"
#include "../filesystem/fs_format.h"
#include "journal_internal.h"

#define MINIRV_JOURNAL_MAGIC 0x4d524a4cU
#define MINIRV_JOURNAL_VERSION 1U

struct minirv_journal_header
{
    u32 magic;
    u32 version;
    u32 sequence;
    u32 entry_count;
    u32 home_blocks[MINIRV_FS_JOURNAL_MAX_ENTRIES];
    u32 payload_crc[MINIRV_FS_JOURNAL_MAX_ENTRIES];
    u32 header_crc;
};

struct minirv_journal_state
{
    struct sleeplock lock;
    i32 initialized;
    i32 active;
    i32 failed;
    u32 start_block;
    u32 block_count;
    u32 total_blocks;
    u32 sequence;
    u32 entry_count;
    struct minirv_buffer *buffers[MINIRV_FS_JOURNAL_MAX_ENTRIES];
    u32 home_blocks[MINIRV_FS_JOURNAL_MAX_ENTRIES];
    /* 避免在 4 KiB 内核栈上叠加完整磁盘块临时数组。 */
    u8 scratch[MINIRV_FS_BLOCK_SIZE];
    u8 original[MINIRV_FS_JOURNAL_MAX_ENTRIES][MINIRV_FS_BLOCK_SIZE];
};

static struct minirv_journal_state journal_state;

_Static_assert(
    sizeof(struct minirv_journal_header) <= MINIRV_FS_BLOCK_SIZE,
    "journal header must fit in one filesystem block");

static void journal_zero(void *destination, usize length)
{
    u8 *bytes;
    usize index;

    bytes = (u8 *)destination;
    for (index = 0U; index < length; index++)
    {
        bytes[index] = 0U;
    }
}

static void journal_copy(
    void *destination,
    const void *source,
    usize length)
{
    u8 *output;
    const u8 *input;
    usize index;

    output = (u8 *)destination;
    input = (const u8 *)source;
    for (index = 0U; index < length; index++)
    {
        output[index] = input[index];
    }
}

static u32 journal_crc32(const void *data, usize length)
{
    const u8 *bytes;
    u32 crc;
    usize index;
    u32 bit;

    bytes = (const u8 *)data;
    crc = 0xffffffffU;
    for (index = 0U; index < length; index++)
    {
        crc ^= (u32)bytes[index];
        for (bit = 0U; bit < 8U; bit++)
        {
            crc = (crc >> 1U) ^
                (0xedb88320U & (0U - (crc & 1U)));
        }
    }
    return ~crc;
}

static i32 journal_block_is_zero(const u8 *block)
{
    usize index;

    for (index = 0U; index < MINIRV_FS_BLOCK_SIZE; index++)
    {
        if (block[index] != 0U)
        {
            return 0;
        }
    }
    return 1;
}

static i32 journal_home_block_is_valid(u32 block_number)
{
    u64 journal_end;

    journal_end =
        (u64)journal_state.start_block +
        (u64)journal_state.block_count;
    if (
        block_number <= 1U ||
        block_number >= journal_state.total_blocks ||
        ((u64)block_number >= (u64)journal_state.start_block &&
         (u64)block_number < journal_end))
    {
        return 0;
    }
    return 1;
}

static i32 journal_clear_header(void)
{
    journal_zero(journal_state.scratch, MINIRV_FS_BLOCK_SIZE);
    return block_device_write(
        journal_state.start_block,
        journal_state.scratch);
}

static i32 journal_restore_untracked_buffer(
    struct minirv_buffer *buffer)
{
    i32 result;

    result = block_device_read(buffer->block_number, buffer->data);
    if (result < 0)
    {
        journal_state.failed = 1;
        return result;
    }
    return buffer_clear_dirty(buffer);
}

static void journal_reset_entries(void)
{
    u32 index;

    for (index = 0U;
         index < MINIRV_FS_JOURNAL_MAX_ENTRIES;
         index++)
    {
        journal_state.buffers[index] = 0;
        journal_state.home_blocks[index] = 0U;
    }
    journal_state.entry_count = 0U;
}

static i32 journal_release_entries(i32 restore)
{
    struct minirv_buffer *buffer;
    u32 index;
    i32 result;
    i32 final_result;

    final_result = MINIRV_OK;
    for (index = 0U; index < journal_state.entry_count; index++)
    {
        buffer = buffer_read(journal_state.home_blocks[index]);
        if (buffer == 0)
        {
            if (final_result == MINIRV_OK)
            {
                final_result = MINIRV_EBUSY;
            }
        }
        else
        {
            if (restore != 0)
            {
                journal_copy(
                    buffer->data,
                    journal_state.original[index],
                    MINIRV_FS_BLOCK_SIZE);
                result = buffer_clear_dirty(buffer);
                if (result < 0 && final_result == MINIRV_OK)
                {
                    final_result = result;
                }
            }
            buffer_release(buffer);
        }
        result = buffer_unpin(journal_state.buffers[index]);
        if (result < 0 && final_result == MINIRV_OK)
        {
            final_result = result;
        }
    }
    journal_reset_entries();
    return final_result;
}

static i32 journal_recover(void)
{
    struct minirv_journal_header header;
    u32 expected_crc;
    u32 saved_crc;
    u32 index;
    u32 other;
    i32 result;

    result = block_device_read(
        journal_state.start_block,
        journal_state.scratch);
    if (result < 0)
    {
        return result;
    }
    journal_copy(&header, journal_state.scratch, sizeof(header));
    if (header.magic == 0U && header.entry_count == 0U)
    {
        return journal_block_is_zero(journal_state.scratch) != 0
            ? MINIRV_OK
            : MINIRV_EIO;
    }
    if (
        header.magic != MINIRV_JOURNAL_MAGIC ||
        header.version != MINIRV_JOURNAL_VERSION ||
        header.entry_count == 0U ||
        header.entry_count > MINIRV_FS_JOURNAL_MAX_ENTRIES)
    {
        return MINIRV_EIO;
    }

    saved_crc = header.header_crc;
    header.header_crc = 0U;
    expected_crc = journal_crc32(&header, sizeof(header));
    if (saved_crc != expected_crc)
    {
        return MINIRV_EIO;
    }

    for (index = 0U; index < header.entry_count; index++)
    {
        if (journal_home_block_is_valid(header.home_blocks[index]) == 0)
        {
            return MINIRV_EIO;
        }
        for (other = 0U; other < index; other++)
        {
            if (header.home_blocks[other] == header.home_blocks[index])
            {
                return MINIRV_EIO;
            }
        }
        result = block_device_read(
            journal_state.start_block + 1U + index,
            journal_state.original[index]);
        if (result < 0)
        {
            return result;
        }
        if (
            journal_crc32(
                journal_state.original[index],
                MINIRV_FS_BLOCK_SIZE) !=
            header.payload_crc[index])
        {
            return MINIRV_EIO;
        }
    }

    for (index = 0U; index < header.entry_count; index++)
    {
        result = block_device_write(
            header.home_blocks[index],
            journal_state.original[index]);
        if (result < 0)
        {
            return result;
        }
    }
    result = journal_clear_header();
    if (result < 0)
    {
        return result;
    }
    journal_state.sequence = header.sequence + 1U;
    return MINIRV_OK;
}

i32 journal_system_init(const struct minirv_superblock *superblock)
{
    i32 result;

    if (superblock == 0)
    {
        return MINIRV_EINVAL;
    }
    journal_zero(&journal_state, sizeof(journal_state));
    sleeplock_init(&journal_state.lock, "fs-journal");
    journal_state.start_block = superblock->journal_start;
    journal_state.block_count = superblock->journal_blocks;
    journal_state.total_blocks = superblock->total_blocks;
    journal_state.sequence = 1U;
    if (
        journal_state.block_count != MINIRV_FS_JOURNAL_BLOCKS ||
        (u64)journal_state.start_block +
                (u64)journal_state.block_count >
            (u64)journal_state.total_blocks)
    {
        return MINIRV_EINVAL;
    }

    result = journal_recover();
    if (result < 0)
    {
        return result;
    }
    journal_state.initialized = 1;
    return MINIRV_OK;
}

i32 journal_begin(void)
{
    if (journal_state.initialized == 0)
    {
#ifdef MINIRV_JOURNAL_TEST_BYPASS
        /* 独立文件系统测试可在未挂载磁盘时沿用无日志路径。 */
        return MINIRV_OK;
#else
        return MINIRV_EAGAIN;
#endif
    }
    sleeplock_acquire(&journal_state.lock);
    if (journal_state.failed != 0 || journal_state.active != 0)
    {
        sleeplock_release(&journal_state.lock);
        return journal_state.failed != 0 ? MINIRV_EIO : MINIRV_EBUSY;
    }
    journal_reset_entries();
    journal_state.active = 1;
    return MINIRV_OK;
}

i32 journal_mark_dirty(struct minirv_buffer *buffer)
{
    u32 index;
    i32 result;

    if (journal_state.initialized == 0)
    {
#ifdef MINIRV_JOURNAL_TEST_BYPASS
        /* 独立文件系统测试保留原 Buffer Cache 语义。 */
        return buffer_mark_dirty(buffer);
#else
        return MINIRV_EAGAIN;
#endif
    }
    if (buffer == 0)
    {
        return MINIRV_EINVAL;
    }
    if (journal_state.active == 0)
    {
#ifdef MINIRV_JOURNAL_TEST_BYPASS
        return buffer_mark_dirty(buffer);
#else
        return MINIRV_EINVAL;
#endif
    }
    if (journal_home_block_is_valid(buffer->block_number) == 0)
    {
        return MINIRV_EINVAL;
    }
    for (index = 0U; index < journal_state.entry_count; index++)
    {
        if (journal_state.home_blocks[index] == buffer->block_number)
        {
            return buffer_mark_dirty(buffer);
        }
    }
    if (journal_state.entry_count >= MINIRV_FS_JOURNAL_MAX_ENTRIES)
    {
        result = journal_restore_untracked_buffer(buffer);
        return result < 0 ? result : MINIRV_ENOSPC;
    }

    index = journal_state.entry_count;
    result = buffer_pin(buffer);
    if (result < 0)
    {
        i32 restore_result = journal_restore_untracked_buffer(buffer);
        return restore_result < 0 ? restore_result : result;
    }
    result = block_device_read(
        buffer->block_number,
        journal_state.original[index]);
    if (result < 0)
    {
        i32 restore_result;

        restore_result = journal_restore_untracked_buffer(buffer);
        (void)buffer_unpin(buffer);
        return restore_result < 0 ? restore_result : result;
    }
    journal_state.buffers[index] = buffer;
    journal_state.home_blocks[index] = buffer->block_number;
    journal_state.entry_count++;

    result = buffer_mark_dirty(buffer);
    if (result < 0)
    {
        journal_state.entry_count--;
        journal_copy(
            buffer->data,
            journal_state.original[index],
            MINIRV_FS_BLOCK_SIZE);
        (void)buffer_clear_dirty(buffer);
        (void)buffer_unpin(buffer);
        journal_state.buffers[index] = 0;
        journal_state.home_blocks[index] = 0U;
    }
    return result;
}

i32 journal_abort(void)
{
    i32 result;

    if (journal_state.initialized == 0)
    {
#ifdef MINIRV_JOURNAL_TEST_BYPASS
        return MINIRV_OK;
#else
        return MINIRV_EAGAIN;
#endif
    }
    if (journal_state.active == 0)
    {
        return MINIRV_EINVAL;
    }
    result = journal_release_entries(1);
    journal_state.active = 0;
    sleeplock_release(&journal_state.lock);
    return result;
}

i32 journal_commit(void)
{
    struct minirv_journal_header header;
    struct minirv_buffer *buffer;
    u32 index;
    i32 result;
    i32 release_result;

    if (journal_state.initialized == 0)
    {
#ifdef MINIRV_JOURNAL_TEST_BYPASS
        return MINIRV_OK;
#else
        return MINIRV_EAGAIN;
#endif
    }
    if (journal_state.active == 0)
    {
        return MINIRV_EINVAL;
    }
    if (journal_state.entry_count == 0U)
    {
        journal_state.active = 0;
        sleeplock_release(&journal_state.lock);
        return MINIRV_OK;
    }

    journal_zero(&header, sizeof(header));
    header.magic = MINIRV_JOURNAL_MAGIC;
    header.version = MINIRV_JOURNAL_VERSION;
    header.sequence = journal_state.sequence;
    header.entry_count = journal_state.entry_count;

    for (index = 0U; index < journal_state.entry_count; index++)
    {
        buffer = buffer_read(journal_state.home_blocks[index]);
        if (buffer == 0)
        {
            result = MINIRV_EBUSY;
            goto fail_before_commit;
        }
        header.home_blocks[index] = journal_state.home_blocks[index];
        header.payload_crc[index] =
            journal_crc32(buffer->data, MINIRV_FS_BLOCK_SIZE);
        result = block_device_write(
            journal_state.start_block + 1U + index,
            buffer->data);
        buffer_release(buffer);
        if (result < 0)
        {
            goto fail_before_commit;
        }
    }

    header.header_crc = 0U;
    header.header_crc = journal_crc32(&header, sizeof(header));
    journal_zero(journal_state.scratch, MINIRV_FS_BLOCK_SIZE);
    journal_copy(journal_state.scratch, &header, sizeof(header));
    result = block_device_write(
        journal_state.start_block,
        journal_state.scratch);
    if (result < 0)
    {
        goto fail_before_commit;
    }

    for (index = 0U; index < journal_state.entry_count; index++)
    {
        buffer = buffer_read(journal_state.home_blocks[index]);
        if (buffer == 0)
        {
            result = MINIRV_EBUSY;
            goto fail_after_commit;
        }
        result = buffer_write_pinned(buffer);
        buffer_release(buffer);
        if (result < 0)
        {
            goto fail_after_commit;
        }
    }
    result = journal_clear_header();
    if (result < 0)
    {
        goto fail_after_commit;
    }

    release_result = journal_release_entries(0);
    journal_state.sequence++;
    journal_state.active = 0;
    sleeplock_release(&journal_state.lock);
    return release_result;

fail_before_commit:
    (void)journal_release_entries(1);
    journal_state.active = 0;
    sleeplock_release(&journal_state.lock);
    return result;

fail_after_commit:
    /* 已写入提交头，不能回滚；禁止后续事务覆盖待恢复日志。 */
    (void)journal_release_entries(0);
    journal_state.failed = 1;
    journal_state.active = 0;
    sleeplock_release(&journal_state.lock);
    return result;
}
