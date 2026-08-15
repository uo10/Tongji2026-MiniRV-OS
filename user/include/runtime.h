#ifndef MINIRV_USER_RUNTIME_H
#define MINIRV_USER_RUNTIME_H

#include "file.h"

typedef unsigned long minirv_size_t;
typedef long minirv_ssize_t;

int minirv_fork(void);
_Noreturn void minirv_exit(int status);
int minirv_wait(int *status);
int minirv_exec(const char *path, const char *const arguments[]);

minirv_ssize_t minirv_read(
    int descriptor,
    void *buffer,
    minirv_size_t length);
minirv_ssize_t minirv_write(
    int descriptor,
    const void *buffer,
    minirv_size_t length);
int minirv_open(const char *path, int flags);
int minirv_close(int descriptor);
int minirv_create(const char *path);
int minirv_unlink(const char *path);
int minirv_mkdir(const char *path);
int minirv_chdir(const char *path);
int minirv_dup(int descriptor);
int minirv_pipe(int descriptors[2]);
int minirv_fstat(
    int descriptor,
    struct minirv_file_stat *status);
int minirv_readdir(
    const char *path,
    unsigned int index,
    struct minirv_directory_entry *entry);

minirv_size_t minirv_strlen(const char *text);
int minirv_strcmp(const char *left, const char *right);
void *minirv_memset(void *destination, int value, minirv_size_t length);
void *minirv_memcpy(
    void *destination,
    const void *source,
    minirv_size_t length);

minirv_ssize_t minirv_write_all(
    int descriptor,
    const void *buffer,
    minirv_size_t length);
int minirv_puts(int descriptor, const char *text);
int minirv_put_line(int descriptor, const char *text);
int minirv_put_integer(int descriptor, long value);
const char *minirv_error_string(int error);

#endif
