#include "../include/runtime.h"

int main(int argc, char **argv)
{
    if (argc > 1 && argv[1] != 0)
    {
        (void)minirv_put_line(1, argv[1]);
    }
    return argc;
}
