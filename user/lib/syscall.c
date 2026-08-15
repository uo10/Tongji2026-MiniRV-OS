#include "../include/runtime.h"
#include "../include/syscall_ids.h"

long minirv_syscall6(
    long number,
    long first,
    long second,
    long third,
    long fourth,
    long fifth,
    long sixth);

static long minirv_call3(long number, long first, long second, long third)
{
    return minirv_syscall6(number, first, second, third, 0, 0, 0);
}

int minirv_fork(void)
{
    return (int)minirv_call3(MINIRV_SYS_FORK, 0, 0, 0);
}

_Noreturn void minirv_exit(int status)
{
    (void)minirv_call3(MINIRV_SYS_EXIT, status, 0, 0);
    for (;;)
    {
    }
}

int minirv_wait(int *status)
{
    return (int)minirv_call3(MINIRV_SYS_WAIT, (long)status, 0, 0);
}

int minirv_exec(const char *path, const char *const arguments[])
{
    return (int)minirv_call3(
        MINIRV_SYS_EXEC, (long)path, (long)arguments, 0);
}

minirv_ssize_t minirv_read(
    int descriptor,
    void *buffer,
    minirv_size_t length)
{
    return minirv_call3(
        MINIRV_SYS_READ, descriptor, (long)buffer, (long)length);
}

minirv_ssize_t minirv_write(
    int descriptor,
    const void *buffer,
    minirv_size_t length)
{
    return minirv_call3(
        MINIRV_SYS_WRITE, descriptor, (long)buffer, (long)length);
}

int minirv_open(const char *path, int flags)
{
    return (int)minirv_call3(MINIRV_SYS_OPEN, (long)path, flags, 0);
}

int minirv_close(int descriptor)
{
    return (int)minirv_call3(MINIRV_SYS_CLOSE, descriptor, 0, 0);
}

int minirv_create(const char *path)
{
    return (int)minirv_call3(MINIRV_SYS_CREATE, (long)path, 0, 0);
}

int minirv_unlink(const char *path)
{
    return (int)minirv_call3(MINIRV_SYS_UNLINK, (long)path, 0, 0);
}

int minirv_mkdir(const char *path)
{
    return (int)minirv_call3(MINIRV_SYS_MKDIR, (long)path, 0, 0);
}

int minirv_chdir(const char *path)
{
    return (int)minirv_call3(MINIRV_SYS_CHDIR, (long)path, 0, 0);
}

int minirv_dup(int descriptor)
{
    return (int)minirv_call3(MINIRV_SYS_DUP, descriptor, 0, 0);
}

int minirv_pipe(int descriptors[2])
{
    return (int)minirv_call3(MINIRV_SYS_PIPE, (long)descriptors, 0, 0);
}

int minirv_fstat(
    int descriptor,
    struct minirv_file_stat *status)
{
    return (int)minirv_call3(
        MINIRV_SYS_FSTAT, descriptor, (long)status, 0);
}

int minirv_readdir(
    const char *path,
    unsigned int index,
    struct minirv_directory_entry *entry)
{
    return (int)minirv_call3(
        MINIRV_SYS_READDIR, (long)path, (long)index, (long)entry);
}
