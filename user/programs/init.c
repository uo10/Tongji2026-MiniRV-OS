#include "../include/runtime.h"

int main(void)
{
    static const char *const arguments[] = {"sh", 0};
    int child;
    int status;

    for (;;)
    {
        child = minirv_fork();
        if (child < 0)
        {
            (void)minirv_put_line(2, "init: fork failed");
            continue;
        }
        if (child == 0)
        {
            (void)minirv_exec("/sh", arguments);
            (void)minirv_put_line(2, "init: cannot execute /sh");
            minirv_exit(127);
        }
        do
        {
            child = minirv_wait(&status);
        } while (child <= 0);
    }
}
