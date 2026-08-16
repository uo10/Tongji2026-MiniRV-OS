#include <string.h>

#include "../../../kernel/include/api/io/storage.h"
#include "../../../kernel/include/base/error.h"
#include "../../../kernel/io/buffer_cache/buffer_cache_internal.h"
#include "mock_block_device.h"

#define MOCK_BLOCK_COUNT 64U

static u8 mock_blocks[MOCK_BLOCK_COUNT][MINIRV_FS_BLOCK_SIZE];
static i32 fail_next_read;
static u32 fail_write_number;
static i32 reenter_on_read;
static u32 reenter_read_block;
static i32 reenter_on_write;
static u32 reenter_write_block;
static u32 reenter_write_requested_block;

u32 mock_block_read_count;
u32 mock_block_write_count;
struct minirv_buffer *mock_reentrant_buffer;

void mock_block_device_reset(void)
{
    u32 block;
    usize index;

    memset(mock_blocks, 0, sizeof(mock_blocks));

    for (block = 0U; block < MOCK_BLOCK_COUNT; block++)
    {
        for (index = 0U; index < MINIRV_FS_BLOCK_SIZE; index++)
        {
            mock_blocks[block][index] = (u8)(block + (u32)index);
        }
    }

    fail_next_read = 0;
    fail_write_number = 0U;
    reenter_on_read = 0;
    reenter_on_write = 0;
    mock_block_read_count = 0U;
    mock_block_write_count = 0U;
    mock_reentrant_buffer = 0;
}

void mock_block_device_fail_write_number(u32 write_number)
{
    fail_write_number = write_number;
}

void mock_block_device_fail_next_read(void)
{
    fail_next_read = 1;
}

void mock_block_device_reenter_read(u32 block_number)
{
    reenter_on_read = 1;
    reenter_read_block = block_number;
    mock_reentrant_buffer = 0;
}

void mock_block_device_reenter_during_write(
    u32 written_block,
    u32 requested_block)
{
    reenter_on_write = 1;
    reenter_write_block = written_block;
    reenter_write_requested_block = requested_block;
    mock_reentrant_buffer = 0;
}

void mock_block_device_set_block(
    u32 block_number,
    const void *source)
{
    if (block_number < MOCK_BLOCK_COUNT && source != 0)
    {
        memcpy(
            mock_blocks[block_number],
            source,
            MINIRV_FS_BLOCK_SIZE);
    }
}

void mock_block_device_get_block(
    u32 block_number,
    void *destination)
{
    if (block_number < MOCK_BLOCK_COUNT && destination != 0)
    {
        memcpy(
            destination,
            mock_blocks[block_number],
            MINIRV_FS_BLOCK_SIZE);
    }
}

i32 block_device_system_init(void)
{
    return MINIRV_OK;
}

u64 block_device_capacity_blocks(void)
{
    return MOCK_BLOCK_COUNT;
}

i32 block_device_read(u32 block_number, void *destination)
{
    if (destination == 0 || block_number >= MOCK_BLOCK_COUNT)
    {
        return MINIRV_EINVAL;
    }

    mock_block_read_count++;

    if (
        reenter_on_read != 0 &&
        block_number == reenter_read_block)
    {
        reenter_on_read = 0;
        mock_reentrant_buffer = buffer_read(block_number);
    }

    if (fail_next_read != 0)
    {
        fail_next_read = 0;
        return MINIRV_EIO;
    }

    memcpy(destination, mock_blocks[block_number], MINIRV_FS_BLOCK_SIZE);
    return MINIRV_OK;
}

i32 block_device_write(u32 block_number, const void *source)
{
    if (source == 0 || block_number >= MOCK_BLOCK_COUNT)
    {
        return MINIRV_EINVAL;
    }

    mock_block_write_count++;

    if (
        fail_write_number != 0U &&
        mock_block_write_count == fail_write_number)
    {
        fail_write_number = 0U;
        return MINIRV_EIO;
    }

    if (
        reenter_on_write != 0 &&
        block_number == reenter_write_block)
    {
        reenter_on_write = 0;
        mock_reentrant_buffer =
            buffer_read(reenter_write_requested_block);

        if (mock_reentrant_buffer != 0)
        {
            buffer_release(mock_reentrant_buffer);
        }
    }

    memcpy(mock_blocks[block_number], source, MINIRV_FS_BLOCK_SIZE);
    return MINIRV_OK;
}
