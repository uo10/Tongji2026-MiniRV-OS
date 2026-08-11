#include "../../include/api/core/process.h"
#include "../../include/api/core/sync.h"
#include "../../include/base/error.h"
#include "../../include/base/types.h"
#include "pipe_internal.h"

struct minirv_pipe_table
{
    struct spinlock lock;
    struct minirv_pipe entries[MINIRV_PIPE_COUNT];
    i32 initialized;
};

static struct minirv_pipe_table pipe_table;

static void pipe_zero(void *destination, usize length)
{
    u8 *bytes;
    usize index;

    bytes = (u8 *)destination;
    for (index = 0U; index < length; index++)
    {
        bytes[index] = 0U;
    }
}

static i32 pipe_pointer_is_valid(const struct minirv_pipe *pipe)
{
    u32 index;

    if (pipe == 0)
    {
        return 0;
    }
    for (index = 0U; index < MINIRV_PIPE_COUNT; index++)
    {
        if (pipe == &pipe_table.entries[index])
        {
            return 1;
        }
    }
    return 0;
}

i32 pipe_system_init(void)
{
    u32 index;

    if (pipe_table.initialized != 0)
    {
        return MINIRV_OK;
    }
    pipe_zero(&pipe_table, sizeof(pipe_table));
    spinlock_init(&pipe_table.lock, "pipe-table");
    for (index = 0U; index < MINIRV_PIPE_COUNT; index++)
    {
        spinlock_init(&pipe_table.entries[index].lock, "pipe");
    }
    pipe_table.initialized = 1;
    return MINIRV_OK;
}

i32 pipe_allocate(struct minirv_pipe **result)
{
    struct minirv_pipe *pipe;
    u32 index;

    if (result == 0)
    {
        return MINIRV_EINVAL;
    }
    if (pipe_table.initialized == 0)
    {
        return MINIRV_EAGAIN;
    }

    spinlock_acquire(&pipe_table.lock);
    for (index = 0U; index < MINIRV_PIPE_COUNT; index++)
    {
        pipe = &pipe_table.entries[index];
        if (pipe->allocated == 0)
        {
            pipe->read_index = 0U;
            pipe->write_index = 0U;
            pipe->readers = 1U;
            pipe->writers = 1U;
            pipe->allocated = 1;
            pipe_zero(pipe->data, sizeof(pipe->data));
            spinlock_release(&pipe_table.lock);
            *result = pipe;
            return MINIRV_OK;
        }
    }
    spinlock_release(&pipe_table.lock);
    return MINIRV_ENFILE;
}

static void pipe_close_endpoint(
    struct minirv_pipe *pipe,
    i32 reader)
{
    i32 release;

    if (pipe_pointer_is_valid(pipe) == 0)
    {
        return;
    }

    release = 0;
    spinlock_acquire(&pipe->lock);
    if (pipe->allocated != 0)
    {
        if (reader != 0 && pipe->readers != 0U)
        {
            pipe->readers--;
        }
        if (reader == 0 && pipe->writers != 0U)
        {
            pipe->writers--;
        }
        process_wakeup(&pipe->read_index);
        process_wakeup(&pipe->write_index);
        if (pipe->readers == 0U && pipe->writers == 0U)
        {
            release = 1;
        }
    }
    spinlock_release(&pipe->lock);

    if (release != 0)
    {
        spinlock_acquire(&pipe_table.lock);
        pipe->allocated = 0;
        spinlock_release(&pipe_table.lock);
    }
}

void pipe_close_reader(struct minirv_pipe *pipe)
{
    pipe_close_endpoint(pipe, 1);
}

void pipe_close_writer(struct minirv_pipe *pipe)
{
    pipe_close_endpoint(pipe, 0);
}

isize pipe_read(
    struct minirv_pipe *pipe,
    void *buffer,
    usize length)
{
    u8 *output;
    usize completed;

    if (
        pipe_pointer_is_valid(pipe) == 0 ||
        (buffer == 0 && length != 0U))
    {
        return MINIRV_EINVAL;
    }
    if (length == 0U)
    {
        return 0;
    }

    output = (u8 *)buffer;
    completed = 0U;
    spinlock_acquire(&pipe->lock);
    while (completed < length)
    {
        while (
            pipe->read_index == pipe->write_index &&
            pipe->writers != 0U)
        {
            process_sleep(&pipe->read_index, &pipe->lock);
        }
        if (pipe->read_index == pipe->write_index)
        {
            break;
        }

        output[completed] =
            pipe->data[pipe->read_index % MINIRV_PIPE_CAPACITY];
        pipe->read_index++;
        completed++;
        process_wakeup(&pipe->write_index);
    }
    spinlock_release(&pipe->lock);
    return (isize)completed;
}

isize pipe_write(
    struct minirv_pipe *pipe,
    const void *buffer,
    usize length)
{
    const u8 *input;
    usize completed;

    if (
        pipe_pointer_is_valid(pipe) == 0 ||
        (buffer == 0 && length != 0U))
    {
        return MINIRV_EINVAL;
    }
    if (length == 0U)
    {
        return 0;
    }

    input = (const u8 *)buffer;
    completed = 0U;
    spinlock_acquire(&pipe->lock);
    while (completed < length)
    {
        if (pipe->readers == 0U)
        {
            spinlock_release(&pipe->lock);
            return completed == 0U
                ? MINIRV_EPIPE
                : (isize)completed;
        }
        while (
            pipe->write_index - pipe->read_index >=
                MINIRV_PIPE_CAPACITY &&
            pipe->readers != 0U)
        {
            process_sleep(&pipe->write_index, &pipe->lock);
        }
        if (pipe->readers == 0U)
        {
            spinlock_release(&pipe->lock);
            return completed == 0U
                ? MINIRV_EPIPE
                : (isize)completed;
        }

        pipe->data[pipe->write_index % MINIRV_PIPE_CAPACITY] =
            input[completed];
        pipe->write_index++;
        completed++;
        process_wakeup(&pipe->read_index);
    }
    spinlock_release(&pipe->lock);
    return (isize)completed;
}
