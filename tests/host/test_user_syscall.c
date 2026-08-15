#include <stdio.h>

#include "../../user/include/runtime.h"
#include "../../user/include/syscall_ids.h"
#include "test_utils.h"

static long captured_number;
static long captured_arguments[6];
static long syscall_result;

long minirv_syscall6(
    long number,
    long first,
    long second,
    long third,
    long fourth,
    long fifth,
    long sixth)
{
    captured_number = number;
    captured_arguments[0] = first;
    captured_arguments[1] = second;
    captured_arguments[2] = third;
    captured_arguments[3] = fourth;
    captured_arguments[4] = fifth;
    captured_arguments[5] = sixth;
    return syscall_result;
}

static void test_readdir_wrapper(void)
{
    struct minirv_directory_entry entry;
    const char *path;

    TEST("user readdir wrapper preserves syscall number and arguments");
    path = "/demo";
    syscall_result = 1;
    ASSERT_EQ(1, minirv_readdir(path, 7U, &entry));
    ASSERT_EQ(MINIRV_SYS_READDIR, captured_number);
    ASSERT_EQ((long)path, captured_arguments[0]);
    ASSERT_EQ(7, captured_arguments[1]);
    ASSERT_EQ((long)&entry, captured_arguments[2]);
    ASSERT_EQ(0, captured_arguments[3]);
    ASSERT_EQ(0, captured_arguments[4]);
    ASSERT_EQ(0, captured_arguments[5]);
}

int main(void)
{
    printf("=== User Syscall Wrapper Tests ===\n\n");
    TEST_BEGIN();
    test_readdir_wrapper();
    TEST_END();
    return tests_failed == 0 ? 0 : 1;
}
