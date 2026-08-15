#include <stdio.h>
#include <string.h>

#include "../../user/include/runtime.h"
#include "test_utils.h"

int minirv_ls_main(int argc, char **argv);

static const char *expected_path;
static const char *names[4];
static unsigned int name_count;
static int readdir_error;
static char output[256];
static unsigned int output_length;

int minirv_readdir(
    const char *path,
    unsigned int index,
    struct minirv_directory_entry *entry)
{
    unsigned int length;

    if (strcmp(path, expected_path) != 0)
    {
        return -1;
    }
    if (readdir_error != 0)
    {
        return readdir_error;
    }
    if (index >= name_count)
    {
        return 0;
    }
    length = (unsigned int)strlen(names[index]);
    memset(entry, 0, sizeof(*entry));
    entry->type = MINIRV_USER_FILE_REGULAR;
    entry->name_length = length;
    memcpy(entry->name, names[index], length);
    return 1;
}

int minirv_put_line(int descriptor, const char *text)
{
    unsigned int length;

    (void)descriptor;
    length = (unsigned int)strlen(text);
    memcpy(output + output_length, text, length);
    output_length += length;
    output[output_length++] = '\n';
    return 0;
}

int minirv_puts(int descriptor, const char *text)
{
    unsigned int length;

    (void)descriptor;
    length = (unsigned int)strlen(text);
    memcpy(output + output_length, text, length);
    output_length += length;
    return 0;
}

const char *minirv_error_string(int error)
{
    (void)error;
    return "not found";
}

static void reset_test(void)
{
    memset(output, 0, sizeof(output));
    output_length = 0U;
    name_count = 0U;
    readdir_error = 0;
}

static void test_default_and_named_directory(void)
{
    char *default_arguments[] = {"ls", 0};
    char *named_arguments[] = {"ls", "demo", 0};

    TEST("ls defaults to cwd and prints enumerated names");
    reset_test();
    expected_path = ".";
    ASSERT_EQ(0, minirv_ls_main(1, default_arguments));
    ASSERT_EQ(0, output_length);

    reset_test();
    expected_path = "demo";
    names[0] = "a.txt";
    names[1] = "subdir";
    name_count = 2U;
    ASSERT_EQ(0, minirv_ls_main(2, named_arguments));
    ASSERT_MEM_EQ("a.txt\nsubdir\n", output, 13U);
}

static void test_error(void)
{
    char *arguments[] = {"ls", "missing", 0};

    TEST("ls reports readdir errors and exits nonzero");
    reset_test();
    expected_path = "missing";
    readdir_error = -3;
    ASSERT_EQ(1, minirv_ls_main(2, arguments));
    ASSERT_MEM_EQ("ls: missing: not found\n", output, 23U);
}

int main(void)
{
    printf("=== ls Program Tests ===\n\n");
    TEST_BEGIN();
    test_default_and_named_directory();
    test_error();
    TEST_END();
    return tests_failed == 0 ? 0 : 1;
}
