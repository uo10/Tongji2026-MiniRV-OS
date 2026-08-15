#ifndef MINIRV_USER_FILE_H
#define MINIRV_USER_FILE_H

/* open(path, flags) 的访问模式；至少指定一项。 */
#define MINIRV_OPEN_READ  0x01
#define MINIRV_OPEN_WRITE 0x02
#define MINIRV_OPEN_VALID_MASK \
    (MINIRV_OPEN_READ | MINIRV_OPEN_WRITE)

/* fstat 返回的用户 ABI 文件类型。 */
enum minirv_user_file_type
{
    MINIRV_USER_FILE_UNKNOWN = 0,
    MINIRV_USER_FILE_DIRECTORY = 1,
    MINIRV_USER_FILE_REGULAR = 2,
    MINIRV_USER_FILE_DEVICE = 3,
    MINIRV_USER_FILE_PIPE = 4,
    MINIRV_USER_FILE_CONSOLE = 5
};

/* 固定为 32 字节；reserved 必须由内核写为 0。 */
struct minirv_file_stat
{
    unsigned int type;
    unsigned int inode_number;
    unsigned long long size;
    unsigned int link_count;
    unsigned int major;
    unsigned int minor;
    unsigned int reserved;
};

_Static_assert(
    sizeof(struct minirv_file_stat) == 32,
    "minirv_file_stat must be 32 bytes");

/*
 * readdir 的固定用户 ABI。该名字容量独立于磁盘目录项布局；
 * name_length 不包含末尾 NUL，未使用字节必须由内核写为 0。
 */
#define MINIRV_DIRECTORY_ENTRY_NAME_CAPACITY 32U

struct minirv_directory_entry
{
    unsigned int type;
    unsigned int name_length;
    char name[MINIRV_DIRECTORY_ENTRY_NAME_CAPACITY];
};

_Static_assert(
    sizeof(struct minirv_directory_entry) == 40,
    "minirv_directory_entry must be 40 bytes");

#endif
