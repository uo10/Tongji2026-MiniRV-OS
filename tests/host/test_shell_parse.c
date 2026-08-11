#include <stdio.h>
#include <string.h>

#include "../../user/programs/shell_parse.h"
#include "test_utils.h"

static void test_empty_and_simple(void)
{
    struct shell_pipeline pipeline;

    TEST("shell parser accepts empty and simple commands");
    ASSERT_EQ(SHELL_PARSE_OK, shell_parse_line("  \t\n", &pipeline));
    ASSERT_EQ(0, pipeline.command_count);
    ASSERT_EQ(
        SHELL_PARSE_OK,
        shell_parse_line("echo hello world", &pipeline));
    ASSERT_EQ(1, pipeline.command_count);
    ASSERT_EQ(3, pipeline.commands[0].argument_count);
    ASSERT_EQ(0, strcmp("echo", pipeline.commands[0].arguments[0]));
    ASSERT_EQ(0, strcmp("hello", pipeline.commands[0].arguments[1]));
    ASSERT_EQ(0, strcmp("world", pipeline.commands[0].arguments[2]));
    ASSERT_TRUE(pipeline.commands[0].arguments[3] == 0);
}

static void test_pipeline_and_redirects(void)
{
    struct shell_pipeline pipeline;

    TEST("shell parser handles adjacent redirects and pipelines");
    ASSERT_EQ(
        SHELL_PARSE_OK,
        shell_parse_line("cat<input|cat|cat>output", &pipeline));
    ASSERT_EQ(3, pipeline.command_count);
    ASSERT_EQ(0, strcmp("input", pipeline.commands[0].input_path));
    ASSERT_TRUE(pipeline.commands[0].output_path == 0);
    ASSERT_EQ(0, strcmp("cat", pipeline.commands[1].arguments[0]));
    ASSERT_EQ(0, strcmp("output", pipeline.commands[2].output_path));
}

static void test_errors(void)
{
    struct shell_pipeline pipeline;
    const char *too_many_arguments =
        "echo 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16";

    TEST("shell parser rejects malformed and unsupported syntax");
    ASSERT_EQ(
        SHELL_PARSE_MISSING_COMMAND,
        shell_parse_line("| cat", &pipeline));
    ASSERT_EQ(
        SHELL_PARSE_MISSING_COMMAND,
        shell_parse_line("cat |", &pipeline));
    ASSERT_EQ(
        SHELL_PARSE_MISSING_REDIRECT,
        shell_parse_line("cat >", &pipeline));
    ASSERT_EQ(
        SHELL_PARSE_DUPLICATE_REDIRECT,
        shell_parse_line("cat < a < b", &pipeline));
    ASSERT_EQ(
        SHELL_PARSE_BAD_REDIRECT_POSITION,
        shell_parse_line("cat > a | cat", &pipeline));
    ASSERT_EQ(
        SHELL_PARSE_TOO_MANY_COMMANDS,
        shell_parse_line("cat|cat|cat|cat|cat", &pipeline));
    ASSERT_EQ(
        SHELL_PARSE_TOO_MANY_ARGUMENTS,
        shell_parse_line(too_many_arguments, &pipeline));
    ASSERT_EQ(
        SHELL_PARSE_UNSUPPORTED,
        shell_parse_line("echo $HOME &", &pipeline));
    ASSERT_EQ(
        0,
        strcmp(
            "unsupported shell syntax",
            shell_parse_error(SHELL_PARSE_UNSUPPORTED)));
}

int main(void)
{
    printf("=== Shell Parser Tests ===\n\n");
    TEST_BEGIN();

    test_empty_and_simple();
    test_pipeline_and_redirects();
    test_errors();

    TEST_END();
    return tests_failed == 0 ? 0 : 1;
}
