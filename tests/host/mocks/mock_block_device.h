#ifndef MINIRV_TEST_MOCK_BLOCK_DEVICE_H
#define MINIRV_TEST_MOCK_BLOCK_DEVICE_H

#include "../../../kernel/include/base/types.h"

struct minirv_buffer;

void mock_block_device_reset(void);
void mock_block_device_fail_next_read(void);
void mock_block_device_fail_write_number(u32 write_number);
void mock_block_device_reenter_read(u32 block_number);
void mock_block_device_reenter_during_write(
    u32 written_block,
    u32 requested_block);
void mock_block_device_set_block(
    u32 block_number,
    const void *source);
void mock_block_device_get_block(
    u32 block_number,
    void *destination);

extern u32 mock_block_read_count;
extern u32 mock_block_write_count;
extern struct minirv_buffer *mock_reentrant_buffer;

#endif
