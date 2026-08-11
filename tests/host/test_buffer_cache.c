#include <stdio.h>
#include <string.h>

#include "../../kernel/include/base/error.h"
#include "../../kernel/io/buffer_cache/buffer_cache_internal.h"
#include "mocks/mock_block_device.h"
#include "test_utils.h"

static void test_setup(void)
{
    mock_block_device_reset();
    ASSERT_EQ(MINIRV_OK, buffer_cache_system_init());
}

static void test_unique_binding_while_loading(void)
{
    struct minirv_buffer *buffer;
    struct minirv_buffer *cached;

    TEST("one block has one buffer while disk read is in flight");
    test_setup();
    mock_block_device_reenter_read(7U);

    buffer = buffer_read(7U);

    ASSERT_TRUE(buffer != 0);
    ASSERT_TRUE(mock_reentrant_buffer == 0);
    ASSERT_EQ(1U, mock_block_read_count);
    ASSERT_EQ(1, buffer->bound);
    ASSERT_EQ(7U, buffer->block_number);

    buffer_release(buffer);
    cached = buffer_read(7U);
    ASSERT_TRUE(cached == buffer);
    ASSERT_EQ(1U, mock_block_read_count);
    buffer_release(cached);
}

static void test_unique_binding_during_dirty_eviction(void)
{
    struct minirv_buffer *buffer;
    struct minirv_buffer *result;
    u32 block;

    TEST("dirty eviction reuses a target block bound during writeback");
    test_setup();

    buffer = buffer_read(1U);
    ASSERT_TRUE(buffer != 0);
    ASSERT_EQ(MINIRV_OK, buffer_mark_dirty(buffer));
    buffer_release(buffer);

    for (block = 2U; block <= MINIRV_BUFFER_CACHE_COUNT; block++)
    {
        buffer = buffer_read(block);
        ASSERT_TRUE(buffer != 0);
        buffer_release(buffer);
    }

    mock_block_device_reenter_during_write(1U, 17U);
    result = buffer_read(17U);

    ASSERT_TRUE(mock_reentrant_buffer != 0);
    ASSERT_TRUE(result == mock_reentrant_buffer);
    ASSERT_EQ(1U, mock_block_write_count);
    ASSERT_EQ(MINIRV_BUFFER_CACHE_COUNT + 1U, mock_block_read_count);
    buffer_release(result);
}

static void test_exclusive_busy_reference_state(void)
{
    struct minirv_buffer *buffer;

    TEST("exclusive access keeps busy/refcount at 1/1 or 0/0");
    test_setup();

    buffer = buffer_read(3U);
    ASSERT_TRUE(buffer != 0);
    ASSERT_EQ(1, buffer->busy);
    ASSERT_EQ(1U, buffer->reference_count);
    ASSERT_TRUE(buffer_read(3U) == 0);
    ASSERT_EQ(1, buffer->busy);
    ASSERT_EQ(1U, buffer->reference_count);

    buffer_release(buffer);
    ASSERT_EQ(0, buffer->busy);
    ASSERT_EQ(0U, buffer->reference_count);
}

static void test_invalid_buffer_pointer(void)
{
    struct minirv_buffer fake;
    struct minirv_buffer *buffer;
    struct minirv_buffer *interior;

    TEST("buffer APIs reject pointers outside or inside cache elements");
    test_setup();
    memset(&fake, 0, sizeof(fake));

    ASSERT_EQ(MINIRV_EINVAL, buffer_mark_dirty(&fake));
    ASSERT_EQ(MINIRV_EINVAL, buffer_write(&fake));
    buffer_release(&fake);

    buffer = buffer_read(5U);
    ASSERT_TRUE(buffer != 0);
    interior = (struct minirv_buffer *)((u8 *)buffer + 1U);
    ASSERT_EQ(MINIRV_EINVAL, buffer_mark_dirty(interior));
    ASSERT_EQ(MINIRV_EINVAL, buffer_write(interior));
    buffer_release(interior);
    ASSERT_EQ(1, buffer->busy);
    ASSERT_EQ(1U, buffer->reference_count);
    buffer_release(buffer);
}

static void test_flush_busy_dirty_semantics(void)
{
    struct minirv_buffer *buffer;

    TEST("flush reports busy until every dirty buffer is written");
    test_setup();

    buffer = buffer_read(9U);
    ASSERT_TRUE(buffer != 0);
    ASSERT_EQ(MINIRV_OK, buffer_mark_dirty(buffer));
    ASSERT_EQ(MINIRV_EBUSY, buffer_cache_flush());
    ASSERT_EQ(0U, mock_block_write_count);
    ASSERT_EQ(1, buffer->dirty);
    ASSERT_EQ(1, buffer->busy);
    ASSERT_EQ(1U, buffer->reference_count);

    buffer_release(buffer);
    ASSERT_EQ(MINIRV_OK, buffer_cache_flush());
    ASSERT_EQ(1U, mock_block_write_count);
    ASSERT_EQ(0, buffer->dirty);
    ASSERT_EQ(0, buffer->busy);
    ASSERT_EQ(0U, buffer->reference_count);
}

static void test_ownership_error_codes(void)
{
    struct minirv_buffer *buffer;

    TEST("valid but unowned buffers return EBUSY for mutation");
    test_setup();

    buffer = buffer_read(11U);
    ASSERT_TRUE(buffer != 0);
    buffer_release(buffer);

    ASSERT_EQ(MINIRV_EBUSY, buffer_mark_dirty(buffer));
    ASSERT_EQ(MINIRV_EBUSY, buffer_write(buffer));
}

int main(void)
{
    printf("=== Buffer Cache Tests ===\n\n");
    TEST_BEGIN();

    test_unique_binding_while_loading();
    test_unique_binding_during_dirty_eviction();
    test_exclusive_busy_reference_state();
    test_invalid_buffer_pointer();
    test_flush_busy_dirty_semantics();
    test_ownership_error_codes();

    TEST_END();
    return tests_failed == 0 ? 0 : 1;
}
