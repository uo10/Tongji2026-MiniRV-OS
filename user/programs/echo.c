#include "../include/runtime.h"

int main(int argc, char **argv)
{
    int index;

    for (index = 1; index < argc; index++)
    {
        if (index != 1 && minirv_puts(1, " ") < 0)
        {
            return 1;
        }
        if (minirv_puts(1, argv[index]) < 0)
        {
            return 1;
        }
    }
    return minirv_puts(1, "\n") < 0 ? 1 : 0;
}
