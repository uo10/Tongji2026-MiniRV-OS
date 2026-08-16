#include <stdio.h>
#include <string.h>

#include "../../kernel/include/base/error.h"
#include "../../kernel/io/buffer_cache/buffer_cache_internal.h"
#include "../../kernel/io/filesystem/fs_format.h"
#include "../../kernel/io/fs_journal/journal_internal.h"
#include "mocks/mock_block_device.h"
#include "test_utils.h"

#define TEST_JOURNAL_START 16U
#define TEST_TARGET_BLOCK 40U

static struct minirv_superblock test_superblock;

static void fill_block(u8 block[MINIRV_FS_BLOCK_SIZE], u8 value)
{
    memset(block, value, MINIRV_FS_BLOCK_SIZE);
}

static void test_setup(void)
{
    u8 zero[MINIRV_FS_BLOCK_SIZE];

    mock_block_device_reset();
    fill_block(zero, 0U);
    mock_block_device_set_block(TEST_JOURNAL_START, zero);
    memset(&test_superblock, 0, sizeof(test_superblock));
    test_superblock.total_blocks = 64U;
    test_superblock.journal_start = TEST_JOURNAL_START;
    test_superblock.journal_blocks = MINIRV_FS_JOURNAL_BLOCKS;
    ASSERT_EQ(MINIRV_OK, buffer_cache_system_init());
    ASSERT_EQ(MINIRV_OK, journal_system_init(&test_superblock));
}

static void journal_change_block(u32 block_number, u8 value)
{
    struct minirv_buffer *buffer;

    buffer = buffer_read(block_number);
    ASSERT_TRUE(buffer != 0);
    fill_block(buffer->data, value);
    ASSERT_EQ(MINIRV_OK, journal_mark_dirty(buffer));
    buffer_release(buffer);
}

static void assert_disk_block(u32 block_number, u8 value)
{
    u8 block[MINIRV_FS_BLOCK_SIZE];
    usize index;

    mock_block_device_get_block(block_number, block);
    for (index = 0U; index < sizeof(block); index++)
    {
        ASSERT_EQ(value, block[index]);
    }
}

static void test_clean_commit(void)
{
    u8 header[MINIRV_FS_BLOCK_SIZE];

    TEST("journal commits payload, home block, and clean header");
    test_setup();
    ASSERT_EQ(MINIRV_OK, journal_begin());
    journal_change_block(TEST_TARGET_BLOCK, 0xa5U);
    ASSERT_EQ(MINIRV_OK, journal_commit());
    assert_disk_block(TEST_TARGET_BLOCK, 0xa5U);
    mock_block_device_get_block(TEST_JOURNAL_START, header);
    ASSERT_EQ(0U, header[0]);
    ASSERT_EQ(4U, mock_block_write_count);
}

static void test_abort_restores_cache_and_disk(void)
{
    struct minirv_buffer *buffer;
    u8 original[MINIRV_FS_BLOCK_SIZE];

    TEST("journal abort restores original cache without home write");
    test_setup();
    mock_block_device_get_block(TEST_TARGET_BLOCK, original);
    ASSERT_EQ(MINIRV_OK, journal_begin());
    journal_change_block(TEST_TARGET_BLOCK, 0x5aU);

    buffer = buffer_read(TEST_TARGET_BLOCK);
    ASSERT_TRUE(buffer != 0);
    ASSERT_EQ(MINIRV_EBUSY, buffer_write(buffer));
    buffer_release(buffer);
    ASSERT_EQ(MINIRV_EBUSY, buffer_cache_flush());

    ASSERT_EQ(MINIRV_OK, journal_abort());
    buffer = buffer_read(TEST_TARGET_BLOCK);
    ASSERT_TRUE(buffer != 0);
    ASSERT_MEM_EQ(original, buffer->data, sizeof(original));
    ASSERT_EQ(0U, buffer->pin_count);
    ASSERT_EQ(0, buffer->dirty);
    buffer_release(buffer);
    ASSERT_EQ(0U, mock_block_write_count);
}

static void test_recovery_after_commit_header(void)
{
    TEST("recovery replays transaction committed before home install");
    test_setup();
    ASSERT_EQ(MINIRV_OK, journal_begin());
    journal_change_block(TEST_TARGET_BLOCK, 0x33U);
    mock_block_device_fail_write_number(3U);
    ASSERT_EQ(MINIRV_EIO, journal_commit());
    ASSERT_EQ(MINIRV_OK, journal_system_init(&test_superblock));
    assert_disk_block(TEST_TARGET_BLOCK, 0x33U);
}

static void test_recovery_after_home_install(void)
{
    TEST("recovery replays idempotently when clear-header write fails");
    test_setup();
    ASSERT_EQ(MINIRV_OK, journal_begin());
    journal_change_block(TEST_TARGET_BLOCK, 0x77U);
    mock_block_device_fail_write_number(4U);
    ASSERT_EQ(MINIRV_EIO, journal_commit());
    assert_disk_block(TEST_TARGET_BLOCK, 0x77U);
    ASSERT_EQ(MINIRV_OK, journal_system_init(&test_superblock));
    assert_disk_block(TEST_TARGET_BLOCK, 0x77U);
}

static void test_uncommitted_failure_is_rolled_back(void)
{
    u8 original[MINIRV_FS_BLOCK_SIZE];
    u8 actual[MINIRV_FS_BLOCK_SIZE];

    TEST("payload failure before commit header leaves home unchanged");
    test_setup();
    mock_block_device_get_block(TEST_TARGET_BLOCK, original);
    ASSERT_EQ(MINIRV_OK, journal_begin());
    journal_change_block(TEST_TARGET_BLOCK, 0x88U);
    mock_block_device_fail_write_number(1U);
    ASSERT_EQ(MINIRV_EIO, journal_commit());
    ASSERT_EQ(MINIRV_OK, journal_system_init(&test_superblock));
    ASSERT_TRUE(mock_block_write_count == 1U);
    mock_block_device_get_block(TEST_TARGET_BLOCK, actual);
    ASSERT_MEM_EQ(original, actual, sizeof(original));
}

static void test_corrupt_payload_is_rejected(void)
{
    u8 original[MINIRV_FS_BLOCK_SIZE];
    u8 payload[MINIRV_FS_BLOCK_SIZE];
    u8 actual[MINIRV_FS_BLOCK_SIZE];

    TEST("recovery rejects a committed payload with bad CRC");
    test_setup();
    mock_block_device_get_block(TEST_TARGET_BLOCK, original);
    ASSERT_EQ(MINIRV_OK, journal_begin());
    journal_change_block(TEST_TARGET_BLOCK, 0xc3U);
    mock_block_device_fail_write_number(3U);
    ASSERT_EQ(MINIRV_EIO, journal_commit());
    mock_block_device_get_block(TEST_JOURNAL_START + 1U, payload);
    payload[17] ^= 0xffU;
    mock_block_device_set_block(TEST_JOURNAL_START + 1U, payload);
    ASSERT_EQ(MINIRV_EIO, journal_system_init(&test_superblock));
    mock_block_device_get_block(TEST_TARGET_BLOCK, actual);
    ASSERT_MEM_EQ(original, actual, sizeof(original));
}

static void test_capacity_and_duplicate_tracking(void)
{
    struct minirv_buffer *buffer;
    u32 index;

    TEST("journal deduplicates blocks and enforces fixed capacity");
    test_setup();
    ASSERT_EQ(MINIRV_OK, journal_begin());
    journal_change_block(30U, 1U);
    journal_change_block(30U, 2U);
    for (index = 1U; index < MINIRV_FS_JOURNAL_MAX_ENTRIES; index++)
    {
        journal_change_block(30U + index, (u8)index);
    }
    buffer = buffer_read(30U + MINIRV_FS_JOURNAL_MAX_ENTRIES);
    ASSERT_TRUE(buffer != 0);
    buffer->data[0] = 0xeeU;
    ASSERT_EQ(MINIRV_ENOSPC, journal_mark_dirty(buffer));
    buffer_release(buffer);
    ASSERT_EQ(MINIRV_OK, journal_abort());
}

int main(void)
{
    printf("=== Filesystem Journal Tests ===\n\n");
    TEST_BEGIN();

    test_clean_commit();
    test_abort_restores_cache_and_disk();
    test_recovery_after_commit_header();
    test_recovery_after_home_install();
    test_uncommitted_failure_is_rolled_back();
    test_corrupt_payload_is_rejected();
    test_capacity_and_duplicate_tracking();

    TEST_END();
    return tests_failed == 0 ? 0 : 1;
}
