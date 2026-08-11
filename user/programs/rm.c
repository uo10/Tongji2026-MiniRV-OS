#include "../include/runtime.h"

int main(int argc, char **argv)
{
    int index;
    int result;
    int failed;

    if (argc < 2)
    {
        (void)minirv_put_line(2, "usage: rm path ...");
        return 1;
    }
    failed = 0;
    for (index = 1; index < argc; index++)
    {
        result = minirv_unlink(argv[index]);
        if (result < 0)
        {
            (void)minirv_puts(2, "rm: ");
            (void)minirv_puts(2, argv[index]);
            (void)minirv_puts(2, ": ");
            (void)minirv_put_line(2, minirv_error_string(result));
            failed = 1;
        }
    }
    return failed;
}
