#include "../include/file.h"
#include "../include/runtime.h"

static int copy_descriptor(int descriptor)
{
    char buffer[256];
    minirv_ssize_t length;

    for (;;)
    {
        length = minirv_read(descriptor, buffer, sizeof(buffer));
        if (length < 0)
        {
            return (int)length;
        }
        if (length == 0)
        {
            return 0;
        }
        if (minirv_write_all(1, buffer, (minirv_size_t)length) != length)
        {
            return -4;
        }
    }
}

static void report_error(const char *path, int error)
{
    (void)minirv_puts(2, "cat: ");
    (void)minirv_puts(2, path);
    (void)minirv_puts(2, ": ");
    (void)minirv_put_line(2, minirv_error_string(error));
}

int main(int argc, char **argv)
{
    int descriptor;
    int result;
    int index;
    int failed;

    if (argc == 1)
    {
        result = copy_descriptor(0);
        if (result < 0)
        {
            report_error("stdin", result);
            return 1;
        }
        return 0;
    }
    failed = 0;
    for (index = 1; index < argc; index++)
    {
        descriptor = minirv_open(argv[index], MINIRV_OPEN_READ);
        if (descriptor < 0)
        {
            report_error(argv[index], descriptor);
            failed = 1;
            continue;
        }
        result = copy_descriptor(descriptor);
        (void)minirv_close(descriptor);
        if (result < 0)
        {
            report_error(argv[index], result);
            failed = 1;
        }
    }
    return failed;
}
