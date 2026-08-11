#ifndef MINIRV_PIPE_INTERNAL_H
#define MINIRV_PIPE_INTERNAL_H

#include "../../include/api/core/sync.h"
#include "../../include/base/types.h"

#define MINIRV_PIPE_COUNT 16U
#define MINIRV_PIPE_CAPACITY 512U

struct minirv_pipe
{
    struct spinlock lock;
    u8 data[MINIRV_PIPE_CAPACITY];
    u64 read_index;
    u64 write_index;
    u32 readers;
    u32 writers;
    i32 allocated;
};

i32 pipe_system_init(void);
i32 pipe_allocate(struct minirv_pipe **result);
void pipe_close_reader(struct minirv_pipe *pipe);
void pipe_close_writer(struct minirv_pipe *pipe);
isize pipe_read(struct minirv_pipe *pipe, void *buffer, usize length);
isize pipe_write(
    struct minirv_pipe *pipe,
    const void *buffer,
    usize length);

#endif
