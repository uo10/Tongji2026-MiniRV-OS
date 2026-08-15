#include "../include/runtime.h"

static void report_error(const char *path, int error)
{
    (void)minirv_puts(2, "ls: ");
    (void)minirv_puts(2, path);
    (void)minirv_puts(2, ": ");
    (void)minirv_put_line(2, minirv_error_string(error));
}

static int list_directory(const char *path)
{
    struct minirv_directory_entry entry;
    unsigned int index;
    int result;

    for (index = 0U;; index++)
    {
        result = minirv_readdir(path, index, &entry);
        if (result < 0)
        {
            report_error(path, result);
            return 1;
        }
        if (result == 0)
        {
            return 0;
        }
        if (minirv_put_line(1, entry.name) < 0)
        {
            report_error(path, -4);
            return 1;
        }
    }
}

int main(int argc, char **argv)
{
    int argument;
    int failed;

    if (argc == 1)
    {
        return list_directory(".");
    }

    failed = 0;
    for (argument = 1; argument < argc; argument++)
    {
        if (list_directory(argv[argument]) != 0)
        {
            failed = 1;
        }
    }
    return failed;
}
