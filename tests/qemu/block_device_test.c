#include "../../kernel/include/api/io/storage.h"
#include "../../kernel/include/base/error.h"
#include "../../kernel/include/base/types.h"
#include "../../kernel/io/filesystem/fs_format.h"
#include "../../kernel/io/filesystem/bitmap_internal.h"
#include "../../kernel/io/filesystem/superblock_internal.h"
#include "block_device_test.h"

#ifdef MINIRV_BLOCK_DEVICE_TEST

#define TEST_UART0_BASE 0x10000000UL
#define TEST_UART_THR 0U
#define TEST_UART_LCR 3U
#define TEST_UART_LSR 5U
#define TEST_UART_LSR_TX_IDLE 0x20U

#define TEST_EXPECTED_BLOCKS 4096U

static u8 read_buffer[MINIRV_FS_BLOCK_SIZE];
static u8 write_buffer[MINIRV_FS_BLOCK_SIZE];

static volatile u8 *test_uart_register(u32 offset)
{
    return (volatile u8 *)(TEST_UART0_BASE + offset);
}

static void test_uart_put_char(char character)
{
    if (character == '\n')
    {
        test_uart_put_char('\r');
    }

    while (
        (*test_uart_register(TEST_UART_LSR) &
         TEST_UART_LSR_TX_IDLE) == 0U)
    {
    }

    *test_uart_register(TEST_UART_THR) = (u8)character;
}

static void test_uart_put_string(const char *text)
{
    while (*text != '\0')
    {
        test_uart_put_char(*text);
        text++;
    }
}

static void test_uart_put_u64(u64 value)
{
    char digits[20];
    usize count = 0U;

    if (value == 0U)
    {
        test_uart_put_char('0');
        return;
    }

    while (value != 0U)
    {
        digits[count] = (char)('0' + value % 10U);
        count++;
        value /= 10U;
    }

    while (count > 0U)
    {
        count--;
        test_uart_put_char(digits[count]);
    }
}

static void test_fail(const char *stage)
{
    test_uart_put_string("[block-test] fail: ");
    test_uart_put_string(stage);
    test_uart_put_string("\n");

    for (;;)
    {
    }
}

static void verify_superblock(void)
{
    const struct minirv_superblock *superblock;

    superblock = filesystem_get_superblock();

    if (
        superblock == 0 ||
        superblock->magic != MINIRV_FS_MAGIC ||
        superblock->format_version != MINIRV_FS_FORMAT_VERSION ||
        superblock->total_blocks != TEST_EXPECTED_BLOCKS ||
        superblock->block_size != MINIRV_FS_BLOCK_SIZE ||
        superblock->journal_start != 16U ||
        superblock->journal_blocks != MINIRV_FS_JOURNAL_BLOCKS ||
        superblock->data_start != 29U)
    {
        test_fail("superblock-fields");
    }
}

static void verify_bitmap(void)
{
    const struct minirv_superblock *superblock;
    u32 allocated_block;

    superblock = filesystem_get_superblock();
    if (superblock == 0)
    {
        test_fail("bitmap-superblock");
    }

    if (bitmap_test(superblock->data_start) != 1)
    {
        test_fail("bitmap-root-used");
    }

    if (
        bitmap_alloc(&allocated_block) != MINIRV_OK ||
        allocated_block != superblock->data_start + 1U ||
        bitmap_test(allocated_block) != 1)
    {
        test_fail("bitmap-alloc");
    }

    if (bitmap_flush() != MINIRV_OK)
    {
        test_fail("bitmap-flush-allocated");
    }

    if (
        bitmap_free(allocated_block) != MINIRV_OK ||
        bitmap_test(allocated_block) != 0 ||
        bitmap_flush() != MINIRV_OK)
    {
        test_fail("bitmap-free");
    }
}

static void verify_root_directory(void)
{
    if (
        block_device_read(
            filesystem_get_superblock()->data_start,
            read_buffer) != MINIRV_OK)
    {
        test_fail("read-root-directory");
    }

    if (
        read_buffer[0] != 1U ||
        read_buffer[1] != 0U ||
        read_buffer[2] != 0U ||
        read_buffer[3] != 0U ||
        read_buffer[4] != '.' ||
        read_buffer[32] != 1U ||
        read_buffer[33] != 0U ||
        read_buffer[34] != 0U ||
        read_buffer[35] != 0U ||
        read_buffer[36] != '.' ||
        read_buffer[37] != '.')
    {
        test_fail("root-directory-entries");
    }
}

static void verify_last_block_io(void)
{
    usize index;

    for (index = 0U; index < MINIRV_FS_BLOCK_SIZE; index++)
    {
        write_buffer[index] = (u8)(index ^ 0x5aU);
        read_buffer[index] = 0U;
    }

    if (
        block_device_write(
            TEST_EXPECTED_BLOCKS - 1U,
            write_buffer) != MINIRV_OK)
    {
        test_fail("write-last-block");
    }

    if (
        block_device_read(
            TEST_EXPECTED_BLOCKS - 1U,
            read_buffer) != MINIRV_OK)
    {
        test_fail("read-last-block");
    }

    for (index = 0U; index < MINIRV_FS_BLOCK_SIZE; index++)
    {
        if (read_buffer[index] != write_buffer[index])
        {
            test_fail("compare-last-block");
        }
    }
}

void block_device_test_run(void)
{
    u64 capacity;

    *test_uart_register(TEST_UART_LCR) = 0x03U;
    test_uart_put_string("[block-test] start\n");

    if (block_device_system_init() != MINIRV_OK)
    {
        test_fail("device-init");
    }

    capacity = block_device_capacity_blocks();
    test_uart_put_string("[block-test] capacity-blocks=");
    test_uart_put_u64(capacity);
    test_uart_put_string("\n");

    if (capacity != TEST_EXPECTED_BLOCKS)
    {
        test_fail("device-capacity");
    }

    if (buffer_cache_system_init() != MINIRV_OK)
    {
        test_fail("buffer-cache-init");
    }

    if (filesystem_init_early() != MINIRV_OK)
    {
        test_fail("filesystem-init-early");
    }

    verify_superblock();
    verify_bitmap();
    verify_root_directory();
    verify_last_block_io();

    if (
        block_device_read(TEST_EXPECTED_BLOCKS, read_buffer) !=
        MINIRV_EINVAL)
    {
        test_fail("read-out-of-range");
    }

    if (
        block_device_write(TEST_EXPECTED_BLOCKS, write_buffer) !=
        MINIRV_EINVAL)
    {
        test_fail("write-out-of-range");
    }

    test_uart_put_string("[block-test] pass\n");

    for (;;)
    {
    }
}

#endif
