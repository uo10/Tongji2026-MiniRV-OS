#include <stdio.h>
#include <string.h>

#include "../../user/include/runtime.h"
#include "test_utils.h"

static char output[256];
static minirv_size_t output_length;
static minirv_size_t maximum_write;

minirv_ssize_t minirv_write(
    int descriptor,
    const void *buffer,
    minirv_size_t length)
{
    minirv_size_t accepted;

    if (descriptor != 1 && descriptor != 2)
    {
        return -11;
    }
    accepted = length;
    if (maximum_write != 0UL && accepted > maximum_write)
    {
        accepted = maximum_write;
    }
    if (output_length + accepted > sizeof(output))
    {
        return -7;
    }
    memcpy(output + output_length, buffer, accepted);
    output_length += accepted;
    return (minirv_ssize_t)accepted;
}

static void reset_output(void)
{
    memset(output, 0, sizeof(output));
    output_length = 0UL;
    maximum_write = 0UL;
}

static void test_memory_and_strings(void)
{
    char source[] = "runtime";
    char destination[8];

    TEST("user runtime string and memory helpers");
    ASSERT_EQ(7, minirv_strlen(source));
    ASSERT_EQ(0, minirv_strcmp("same", "same"));
    ASSERT_TRUE(minirv_strcmp("a", "b") < 0);
    ASSERT_TRUE(minirv_strcmp("long", "lon") > 0);
    (void)minirv_memset(destination, 'x', sizeof(destination));
    ASSERT_MEM_EQ("xxxxxxxx", destination, sizeof(destination));
    (void)minirv_memcpy(destination, source, sizeof(source));
    ASSERT_MEM_EQ(source, destination, sizeof(source));
}

static void test_output_helpers(void)
{
    TEST("user runtime output retries short writes and formats integers");
    reset_output();
    maximum_write = 2UL;
    ASSERT_EQ(6, minirv_write_all(1, "abcdef", 6UL));
    ASSERT_MEM_EQ("abcdef", output, 6U);

    reset_output();
    ASSERT_EQ(0, minirv_put_line(1, "hello"));
    ASSERT_MEM_EQ("hello\n", output, 6U);
    reset_output();
    ASSERT_EQ(0, minirv_put_integer(2, -12345));
    ASSERT_MEM_EQ("-12345", output, 6U);
    ASSERT_TRUE(minirv_strcmp(
        minirv_error_string(-16), "directory not empty") == 0);
}

int main(void)
{
    printf("=== User Runtime Tests ===\n\n");
    TEST_BEGIN();

    test_memory_and_strings();
    test_output_helpers();

    TEST_END();
    return tests_failed == 0 ? 0 : 1;
}
