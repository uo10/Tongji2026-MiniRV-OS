#include "../include/api/io/console.h"
#include "../include/api/io/file_syscalls.h"
#include "../include/api/io/storage.h"
#include "../include/base/error.h"
#include "../include/base/types.h"
#include "../io/buffer_cache/buffer_cache_internal.h"
#include "../io/console/console_internal.h"
#include "../io/filesystem/bitmap_internal.h"
#include "../io/filesystem/directory_internal.h"
#include "../io/filesystem/file_internal.h"
#include "../io/filesystem/inode_internal.h"
#include "../io/filesystem/namespace_internal.h"
#include "../io/filesystem/path_internal.h"
#include "../io/filesystem/superblock_internal.h"
#include "../io/process_io/process_io_internal.h"
#include "../io/uart/uart_internal.h"
#include "../../user/include/file.h"
#include "../../user/include/syscall_ids.h"

static void test_puts(const char *text)
{
    while (*text != '\0')
    {
        uart_put_char((i32)*text);
        text++;
    }
}

static void test_put_u64(u64 value)
{
    char digits[21];
    usize count;

    count = 0U;
    do
    {
        digits[count] = (char)('0' + value % 10U);
        value /= 10U;
        count++;
    } while (value != 0U);

    while (count != 0U)
    {
        count--;
        uart_put_char((i32)digits[count]);
    }
}

static void test_pass(const char *name)
{
    test_puts("[PASS] ");
    test_puts(name);
    test_puts("\n");
}

static void test_fail(const char *name)
{
    test_puts("[FAIL] ");
    test_puts(name);
    test_puts("\n");

    for (;;)
    {
    }
}

static const struct minirv_superblock *
initialize_storage(void)
{
    const struct minirv_superblock *superblock;

    if (block_device_system_init() != MINIRV_OK)
    {
        test_fail("virtio");
    }
    test_pass("virtio");

    if (buffer_cache_system_init() != MINIRV_OK)
    {
        test_fail("buffer_cache");
    }
    test_pass("buffer_cache");

    if (filesystem_init_early() != MINIRV_OK)
    {
        test_fail("filesystem_init_early");
    }

    superblock = filesystem_get_superblock();
    if (
        superblock == 0 ||
        superblock->total_blocks == 0U ||
        superblock->data_start >= superblock->total_blocks)
    {
        test_fail("superblock");
    }
    test_pass("superblock");

    if (bitmap_test(superblock->data_start) != 1)
    {
        test_fail("bitmap");
    }
    test_pass("bitmap");

    return superblock;
}

static void test_console_input(void)
{
    static const u8 expected[] = {'a', 'b', 'd', '\n'};
    u8 line[8];
    isize length;
    usize index;

    test_puts("[TEST] uart to console input\n");
    test_puts("[READY] console-input\n");

    for (;;)
    {
        i32 character;

        character = uart_try_get_char();
        if (character >= 0)
        {
            console_receive_char(character);
        }

        length = console_try_read_kernel(line, sizeof(line));
        if (length > 0)
        {
            if ((usize)length != sizeof(expected))
            {
                test_fail("console_input");
            }

            for (index = 0U; index < sizeof(expected); index++)
            {
                if (line[index] != expected[index])
                {
                    test_fail("console_input");
                }
            }

            test_pass("console_input");
            return;
        }
    }
}

static void test_block_cache(void)
{
    struct minirv_buffer *first;
    struct minirv_buffer *second;
    const u32 test_block = 128U;

    test_puts("[TEST] block cache miss\n");
    first = buffer_read(test_block);
    if (
        first == 0 ||
        first->bound != 1 ||
        first->valid != 1 ||
        first->block_number != test_block ||
        first->busy != 1 ||
        first->reference_count != 1U)
    {
        test_fail("cache_miss");
    }
    test_pass("cache_miss");

    test_puts("[TEST] block cache duplicate prevention\n");
    if (buffer_read(test_block) != 0)
    {
        test_fail("cache_unique");
    }
    test_pass("cache_unique");

    buffer_release(first);
    if (first->busy != 0 || first->reference_count != 0U)
    {
        test_fail("cache_release");
    }

    test_puts("[TEST] block cache hit\n");
    second = buffer_read(test_block);
    if (
        second != first ||
        second->busy != 1 ||
        second->reference_count != 1U)
    {
        test_fail("cache_hit");
    }
    test_pass("cache_hit");

    buffer_release(second);
    test_pass("cache_release");
}

static void test_bitmap_allocation(void)
{
    u32 first;
    u32 second;
    u32 third;
    u32 reused;

    test_puts("[TEST] bitmap allocation\n");
    if (
        bitmap_alloc(&first) != MINIRV_OK ||
        bitmap_alloc(&second) != MINIRV_OK ||
        bitmap_alloc(&third) != MINIRV_OK ||
        second != first + 1U ||
        third != second + 1U)
    {
        test_fail("bitmap_sequence");
    }
    test_pass("bitmap_sequence");

    test_puts("[TEST] bitmap reuse\n");
    if (
        bitmap_free(second) != MINIRV_OK ||
        bitmap_alloc(&reused) != MINIRV_OK ||
        reused != second)
    {
        test_fail("bitmap_reuse");
    }
    test_pass("bitmap_reuse");

    test_puts("[TEST] bitmap dirty flush\n");
    if (bitmap_flush() != MINIRV_OK)
    {
        test_fail("bitmap_flush");
    }

    /* 丢弃全部缓存后重新从 VirtIO 读取，验证写回而非仅内存命中。 */
    if (
        buffer_cache_system_init() != MINIRV_OK ||
        filesystem_init_early() != MINIRV_OK ||
        bitmap_test(first) != 1 ||
        bitmap_test(second) != 1 ||
        bitmap_test(third) != 1)
    {
        test_fail("bitmap_flush");
    }
    test_pass("bitmap_flush");

    if (
        bitmap_free(first) != MINIRV_OK ||
        bitmap_free(second) != MINIRV_OK ||
        bitmap_free(third) != MINIRV_OK ||
        bitmap_flush() != MINIRV_OK)
    {
        test_fail("bitmap_cleanup");
    }
}

static void test_inode_data(void)
{
    static u8 source[
        MINIRV_FS_DIRECT_BLOCKS * MINIRV_FS_BLOCK_SIZE + 17U];
    static u8 destination[sizeof(source)];
    struct minirv_inode *inode;
    isize io_result;
    usize index;

    test_puts("[TEST] inode direct and indirect data\n");
    if (filesystem_init_late() != MINIRV_OK)
    {
        test_fail("inode_init");
    }
    test_pass("inode_init");

    if (
        inode_allocate(MINIRV_INODE_FILE, &inode) != MINIRV_OK ||
        inode_lock(inode) != MINIRV_OK)
    {
        test_fail("inode_allocate");
    }

    for (index = 0U; index < sizeof(source); index++)
    {
        source[index] = (u8)(index * 13U + 7U);
        destination[index] = 0U;
    }

    io_result = inode_write(inode, source, sizeof(source), 0U);
    if (io_result != (isize)sizeof(source))
    {
        test_puts("[TEST] inode_write_result=");
        test_put_u64((u64)io_result);
        test_puts("\n");
        test_fail("inode_write");
    }
    test_pass("inode_write");

    if (
        inode_read(inode, destination, sizeof(destination), 0U) !=
        (isize)sizeof(destination))
    {
        test_fail("inode_read");
    }
    test_pass("inode_read");

    for (index = 0U; index < sizeof(source); index++)
    {
        if (source[index] != destination[index])
        {
            test_fail("inode_compare");
        }
    }
    test_pass("inode_io");

    if (inode_free(inode) != MINIRV_OK)
    {
        test_fail("inode_truncate");
    }
    inode_unlock(inode);
    if (
        inode_put(inode) != MINIRV_OK ||
        buffer_cache_flush() != MINIRV_OK)
    {
        test_fail("inode_truncate");
    }
    test_pass("inode_truncate");
}

static void test_directory_entries(void)
{
    struct minirv_inode *root;
    struct minirv_inode *child;
    struct minirv_inode *file;
    struct minirv_inode *found;
    struct minirv_inode *removed;
    u32 child_number;
    u32 file_number;
    i32 empty;

    test_puts("[TEST] directory entries\n");
    if (
        inode_get(MINIRV_FS_ROOT_INODE, &root) != MINIRV_OK ||
        inode_allocate(MINIRV_INODE_DIRECTORY, &child) != MINIRV_OK ||
        inode_allocate(MINIRV_INODE_FILE, &file) != MINIRV_OK)
    {
        test_fail("directory_allocate");
    }

    if (
        directory_initialize(child, root) != MINIRV_OK ||
        directory_insert(root, "child", 5U, child) != MINIRV_OK ||
        directory_lookup(root, "child", 5U, &found) != MINIRV_OK ||
        found->number != child->number)
    {
        test_fail("directory_lookup");
    }
    child_number = child->number;
    file_number = file->number;
    (void)inode_put(found);
    test_pass("directory_lookup");

    /*
     * 丢弃全部引用和缓存后重新加载，确认目录项和目标 inode 已经写入磁盘。
     */
    (void)inode_put(file);
    (void)inode_put(child);
    (void)inode_put(root);
    if (
        buffer_cache_flush() != MINIRV_OK ||
        buffer_cache_system_init() != MINIRV_OK ||
        filesystem_init_early() != MINIRV_OK ||
        filesystem_init_late() != MINIRV_OK ||
        inode_get(MINIRV_FS_ROOT_INODE, &root) != MINIRV_OK ||
        directory_lookup(root, "child", 5U, &child) != MINIRV_OK ||
        child->number != child_number ||
        inode_get(file_number, &file) != MINIRV_OK)
    {
        test_fail("directory_persistence");
    }
    test_pass("directory_persistence");

    if (
        directory_is_empty(child, &empty) != MINIRV_OK ||
        empty == 0 ||
        directory_insert(child, "file", 4U, file) != MINIRV_OK ||
        directory_is_empty(child, &empty) != MINIRV_OK ||
        empty != 0)
    {
        test_fail("directory_empty");
    }

    if (
        directory_remove(child, "file", 4U, &removed) != MINIRV_OK ||
        removed->number != file->number)
    {
        test_fail("directory_remove");
    }
    (void)inode_put(removed);
    if (
        directory_is_empty(child, &empty) != MINIRV_OK ||
        empty == 0 ||
        directory_remove(root, "child", 5U, &removed) != MINIRV_OK ||
        removed->number != child->number)
    {
        test_fail("directory_remove");
    }
    (void)inode_put(removed);
    if (directory_lookup(root, "child", 5U, &found) != MINIRV_ENOENT)
    {
        test_fail("directory_remove");
    }
    test_pass("directory_remove");

    if (inode_lock(file) != MINIRV_OK)
    {
        test_fail("directory_cleanup");
    }
    if (inode_free(file) != MINIRV_OK)
    {
        test_fail("directory_cleanup");
    }
    inode_unlock(file);
    (void)inode_put(file);

    if (inode_lock(child) != MINIRV_OK)
    {
        test_fail("directory_cleanup");
    }
    if (inode_free(child) != MINIRV_OK)
    {
        test_fail("directory_cleanup");
    }
    inode_unlock(child);
    (void)inode_put(child);
    (void)inode_put(root);

    if (buffer_cache_flush() != MINIRV_OK)
    {
        test_fail("directory_cleanup");
    }
    test_pass("directory_entries");
}

static void test_path_resolution(void)
{
    struct minirv_inode *root;
    struct minirv_inode *alpha;
    struct minirv_inode *beta;
    struct minirv_inode *file;
    struct minirv_inode *found;
    struct minirv_inode *parent;
    struct minirv_inode *removed;
    char name[MINIRV_FS_NAME_MAX];
    usize name_length;
    i32 trailing_slash;
    u32 file_number;

    test_puts("[TEST] path resolution\n");
    if (
        inode_get(MINIRV_FS_ROOT_INODE, &root) != MINIRV_OK ||
        inode_allocate(MINIRV_INODE_DIRECTORY, &alpha) != MINIRV_OK ||
        inode_allocate(MINIRV_INODE_DIRECTORY, &beta) != MINIRV_OK ||
        inode_allocate(MINIRV_INODE_FILE, &file) != MINIRV_OK ||
        directory_initialize(alpha, root) != MINIRV_OK ||
        directory_initialize(beta, alpha) != MINIRV_OK ||
        directory_insert(root, "alpha", 5U, alpha) != MINIRV_OK ||
        directory_insert(alpha, "beta", 4U, beta) != MINIRV_OK ||
        directory_insert(beta, "file", 4U, file) != MINIRV_OK)
    {
        test_fail("path_setup");
    }
    file_number = file->number;

    if (
        path_resolve(
            0,
            "/alpha//./beta/file",
            19U,
            &found) != MINIRV_OK ||
        found->number != file_number)
    {
        test_fail("path_absolute");
    }
    (void)inode_put(found);
    test_pass("path_absolute");

    if (
        path_resolve(alpha, "beta/../beta/file", 17U, &found) !=
            MINIRV_OK ||
        found->number != file_number)
    {
        test_fail("path_relative");
    }
    (void)inode_put(found);
    test_pass("path_relative");

    if (
        path_resolve_parent(
            0,
            "/alpha/beta/file/",
            17U,
            &parent,
            name,
            &name_length,
            &trailing_slash) != MINIRV_OK ||
        parent->number != beta->number ||
        name_length != 4U ||
        name[0] != 'f' ||
        name[1] != 'i' ||
        name[2] != 'l' ||
        name[3] != 'e' ||
        trailing_slash == 0)
    {
        test_fail("path_parent");
    }
    (void)inode_put(parent);
    test_pass("path_parent");

    if (
        path_resolve(0, "/alpha/beta/file/", 17U, &found) !=
            MINIRV_ENOTDIR ||
        path_resolve(0, "/alpha/beta/", 12U, &found) != MINIRV_OK ||
        found->number != beta->number)
    {
        test_fail("path_trailing_slash");
    }
    (void)inode_put(found);
    test_pass("path_trailing_slash");

    (void)inode_put(file);
    (void)inode_put(beta);
    (void)inode_put(alpha);
    (void)inode_put(root);
    if (
        buffer_cache_flush() != MINIRV_OK ||
        buffer_cache_system_init() != MINIRV_OK ||
        filesystem_init_early() != MINIRV_OK ||
        filesystem_init_late() != MINIRV_OK ||
        path_resolve(0, "/alpha/beta/file", 16U, &file) != MINIRV_OK ||
        file->number != file_number ||
        path_resolve(0, "/alpha/beta", 11U, &beta) != MINIRV_OK ||
        path_resolve(0, "/alpha", 6U, &alpha) != MINIRV_OK ||
        inode_get(MINIRV_FS_ROOT_INODE, &root) != MINIRV_OK)
    {
        test_fail("path_persistence");
    }
    test_pass("path_persistence");

    if (
        directory_remove(beta, "file", 4U, &removed) != MINIRV_OK ||
        inode_put(removed) != MINIRV_OK ||
        directory_remove(alpha, "beta", 4U, &removed) != MINIRV_OK ||
        inode_put(removed) != MINIRV_OK ||
        directory_remove(root, "alpha", 5U, &removed) != MINIRV_OK ||
        inode_put(removed) != MINIRV_OK)
    {
        test_fail("path_cleanup");
    }

    if (inode_lock(file) != MINIRV_OK)
    {
        test_fail("path_cleanup");
    }
    if (inode_free(file) != MINIRV_OK)
    {
        test_fail("path_cleanup");
    }
    inode_unlock(file);
    (void)inode_put(file);

    if (inode_lock(beta) != MINIRV_OK)
    {
        test_fail("path_cleanup");
    }
    if (inode_free(beta) != MINIRV_OK)
    {
        test_fail("path_cleanup");
    }
    inode_unlock(beta);
    (void)inode_put(beta);

    if (inode_lock(alpha) != MINIRV_OK)
    {
        test_fail("path_cleanup");
    }
    if (inode_free(alpha) != MINIRV_OK)
    {
        test_fail("path_cleanup");
    }
    inode_unlock(alpha);
    (void)inode_put(alpha);
    (void)inode_put(root);

    if (buffer_cache_flush() != MINIRV_OK)
    {
        test_fail("path_cleanup");
    }
    test_pass("path_resolution");
}

static void test_file_objects(void)
{
    static const char payload[] = "qemu-file-object";
    struct minirv_inode *root;
    struct minirv_inode *directory;
    struct vfs_file *file;
    struct vfs_file *opened;
    struct vfs_file *reader;
    struct vfs_file *writer;
    struct minirv_file_stat status_buffer;
    char data[sizeof(payload)];
    usize index;

    test_puts("[TEST] file objects and namespace\n");
    if (
        vfs_file_system_init() != MINIRV_OK ||
        inode_get(MINIRV_FS_ROOT_INODE, &root) != MINIRV_OK ||
        namespace_create(root, "/iofile", 7U, &file) != MINIRV_OK ||
        vfs_file_write(file, payload, sizeof(payload) - 1U) !=
            (isize)(sizeof(payload) - 1U) ||
        vfs_file_stat(file, &status_buffer) != MINIRV_OK ||
        status_buffer.type != MINIRV_USER_FILE_REGULAR ||
        status_buffer.size != sizeof(payload) - 1U)
    {
        test_fail("file_object_write");
    }
    test_pass("file_object_write");

    if (namespace_unlink(root, "/iofile", 7U) != MINIRV_EBUSY)
    {
        test_fail("file_object_busy");
    }
    vfs_file_close(file);

    if (
        inode_put(root) != MINIRV_OK ||
        buffer_cache_flush() != MINIRV_OK ||
        buffer_cache_system_init() != MINIRV_OK ||
        filesystem_init_early() != MINIRV_OK ||
        filesystem_init_late() != MINIRV_OK ||
        vfs_file_system_init() != MINIRV_OK ||
        inode_get(MINIRV_FS_ROOT_INODE, &root) != MINIRV_OK)
    {
        test_fail("file_object_persistence");
    }

    if (
        vfs_open_kernel("/iofile", &opened) != MINIRV_OK ||
        vfs_read_at(opened, data, sizeof(payload) - 1U, 0U) !=
            (isize)(sizeof(payload) - 1U))
    {
        test_fail("file_object_read_at");
    }
    for (index = 0U; index < sizeof(payload) - 1U; index++)
    {
        if (data[index] != payload[index])
        {
            test_fail("file_object_read_at");
        }
    }
    vfs_close_kernel(opened);
    test_pass("file_object_persistence");

    if (
        namespace_mkdir(root, "/iodir", 6U) != MINIRV_OK ||
        namespace_resolve_directory(
            root, "/iodir", 6U, &directory) != MINIRV_OK ||
        namespace_create(directory, "child", 5U, &file) != MINIRV_OK)
    {
        test_fail("namespace_directory");
    }
    vfs_file_close(file);
    if (
        namespace_unlink(root, "/iodir", 6U) != MINIRV_ENOTEMPTY ||
        namespace_unlink(directory, "child", 5U) != MINIRV_OK ||
        namespace_unlink(root, "/iodir", 6U) != MINIRV_EBUSY ||
        inode_put(directory) != MINIRV_OK ||
        namespace_unlink(root, "/iodir/", 7U) != MINIRV_OK)
    {
        test_fail("namespace_directory");
    }
    test_pass("namespace_directory");

    if (
        vfs_file_create_pipe(&reader, &writer) != MINIRV_OK ||
        vfs_file_write(writer, "pipe", 4U) != 4 ||
        vfs_file_read(reader, data, 4U) != 4 ||
        data[0] != 'p' || data[1] != 'i' ||
        data[2] != 'p' || data[3] != 'e')
    {
        test_fail("pipe_object");
    }
    vfs_file_close(writer);
    if (vfs_file_read(reader, data, 1U) != 0)
    {
        test_fail("pipe_object");
    }
    vfs_file_close(reader);
    test_pass("pipe_object");

    if (
        namespace_unlink(root, "/iofile", 7U) != MINIRV_OK ||
        inode_put(root) != MINIRV_OK ||
        buffer_cache_flush() != MINIRV_OK)
    {
        test_fail("file_object_cleanup");
    }
    test_pass("file_objects");
}

static void test_process_io_context(void)
{
    struct process_io *parent;
    struct process_io *child;
    struct minirv_inode *root;
    struct minirv_inode *cwd;
    struct minirv_inode *child_cwd;
    struct vfs_file *reader;
    struct vfs_file *writer;
    struct vfs_file *file;
    file_descriptor_t descriptors[2];
    file_descriptor_t duplicate;
    char data[4];

    test_puts("[TEST] process I/O context\n");
    parent = process_io_create();
    if (parent == 0)
    {
        test_fail("process_io_create");
    }
    file = process_io_acquire_file(parent, 0);
    if (file == 0)
    {
        test_fail("process_io_create");
    }
    vfs_file_close(file);
    file = process_io_acquire_file(parent, 1);
    if (file == 0)
    {
        test_fail("process_io_create");
    }
    vfs_file_close(file);
    file = process_io_acquire_file(parent, 2);
    if (file == 0)
    {
        test_fail("process_io_create");
    }
    vfs_file_close(file);
    test_pass("process_io_create");

    duplicate = process_io_duplicate_file(parent, 1);
    if (duplicate != 3 || process_io_close_file(parent, duplicate) != MINIRV_OK)
    {
        test_fail("process_io_dup");
    }
    test_pass("process_io_dup");

    if (
        vfs_file_create_pipe(&reader, &writer) != MINIRV_OK ||
        process_io_install_pair(parent, reader, writer, descriptors) !=
            MINIRV_OK ||
        descriptors[0] != 3 || descriptors[1] != 4)
    {
        test_fail("process_io_pipe");
    }
    reader = process_io_acquire_file(parent, descriptors[0]);
    writer = process_io_acquire_file(parent, descriptors[1]);
    if (
        reader == 0 || writer == 0 ||
        vfs_file_write(writer, "ctx", 3U) != 3 ||
        vfs_file_read(reader, data, 3U) != 3 ||
        data[0] != 'c' || data[1] != 't' || data[2] != 'x')
    {
        test_fail("process_io_pipe");
    }
    vfs_file_close(writer);
    vfs_file_close(reader);
    test_pass("process_io_pipe");

    if (
        inode_get(MINIRV_FS_ROOT_INODE, &root) != MINIRV_OK ||
        namespace_mkdir(root, "/cwd", 4U) != MINIRV_OK ||
        namespace_resolve_directory(root, "/cwd", 4U, &cwd) != MINIRV_OK ||
        process_io_replace_cwd(parent, cwd) != MINIRV_OK)
    {
        test_fail("process_io_cwd");
    }
    child = process_io_clone(parent);
    if (
        child == 0 ||
        process_io_acquire_cwd(child, &child_cwd) != MINIRV_OK ||
        child_cwd->number != cwd->number)
    {
        test_fail("process_io_clone");
    }
    (void)inode_put(child_cwd);
    process_io_destroy(child);
    process_io_destroy(parent);
    if (
        namespace_unlink(root, "/cwd", 4U) != MINIRV_OK ||
        inode_put(root) != MINIRV_OK)
    {
        test_fail("process_io_cwd");
    }
    test_pass("process_io_clone");
    test_pass("process_io_context");
}

static void test_file_syscall_path(void)
{
    struct process_io *io;
    struct minirv_file_stat status;
    file_descriptor_t descriptor;
    file_descriptor_t pipe_descriptors[2];
    char output[4];

    test_puts("[TEST] file syscall integration\n");
    test_syscall_reset();
    if (file_syscalls_register() != MINIRV_OK)
    {
        test_fail("file_syscall_register");
    }
    io = process_io_create();
    if (io == 0)
    {
        test_fail("file_syscall_context");
    }
    test_process_set_io(io);

    test_syscall_set_address(0, (vaddr_t)"/syscall-file");
    descriptor = (file_descriptor_t)test_syscall_invoke(MINIRV_SYS_CREATE);
    if (descriptor != 3)
    {
        test_fail("file_syscall_create");
    }
    test_syscall_set_i32(0, descriptor);
    test_syscall_set_address(1, (vaddr_t)"data");
    test_syscall_set_i32(2, 4);
    if (test_syscall_invoke(MINIRV_SYS_WRITE) != 4)
    {
        test_fail("file_syscall_write");
    }
    test_syscall_set_i32(0, descriptor);
    test_syscall_set_address(1, (vaddr_t)&status);
    if (
        test_syscall_invoke(MINIRV_SYS_FSTAT) != MINIRV_OK ||
        status.type != MINIRV_USER_FILE_REGULAR || status.size != 4U)
    {
        test_fail("file_syscall_fstat");
    }
    test_syscall_set_i32(0, descriptor);
    if (test_syscall_invoke(MINIRV_SYS_CLOSE) != MINIRV_OK)
    {
        test_fail("file_syscall_close");
    }

    test_syscall_set_address(0, (vaddr_t)"/syscall-file");
    test_syscall_set_i32(1, MINIRV_OPEN_READ);
    descriptor = (file_descriptor_t)test_syscall_invoke(MINIRV_SYS_OPEN);
    test_syscall_set_i32(0, descriptor);
    test_syscall_set_address(1, (vaddr_t)output);
    test_syscall_set_i32(2, 4);
    if (
        descriptor != 3 || test_syscall_invoke(MINIRV_SYS_READ) != 4 ||
        output[0] != 'd' || output[1] != 'a' ||
        output[2] != 't' || output[3] != 'a')
    {
        test_fail("file_syscall_read");
    }
    test_syscall_set_i32(0, descriptor);
    (void)test_syscall_invoke(MINIRV_SYS_CLOSE);

    test_syscall_set_address(0, (vaddr_t)pipe_descriptors);
    if (
        test_syscall_invoke(MINIRV_SYS_PIPE) != MINIRV_OK ||
        pipe_descriptors[0] != 3 || pipe_descriptors[1] != 4)
    {
        test_fail("file_syscall_pipe");
    }
    test_syscall_set_i32(0, pipe_descriptors[1]);
    (void)test_syscall_invoke(MINIRV_SYS_CLOSE);
    test_syscall_set_i32(0, pipe_descriptors[0]);
    (void)test_syscall_invoke(MINIRV_SYS_CLOSE);

    test_syscall_set_address(0, (vaddr_t)"/syscall-file");
    if (test_syscall_invoke(MINIRV_SYS_UNLINK) != MINIRV_OK)
    {
        test_fail("file_syscall_unlink");
    }
    test_process_set_io(0);
    process_io_destroy(io);
    test_pass("file_syscalls");
}

static void test_block_bounds(
    const struct minirv_superblock *superblock)
{
    u8 block[MINIRV_FS_BLOCK_SIZE];

    test_puts("[TEST] block bounds\n");
    if (
        block_device_read(superblock->total_blocks, block) !=
            MINIRV_EINVAL ||
        block_device_write(superblock->total_blocks, block) !=
            MINIRV_EINVAL)
    {
        test_fail("block_bounds");
    }
    test_pass("block_bounds");
}

static void test_buffer_exhaustion(void)
{
    struct minirv_buffer *held[MINIRV_BUFFER_CACHE_COUNT];
    struct minirv_buffer *again;
    u32 index;

    test_puts("[TEST] buffer exhaustion\n");
    for (index = 0U; index < MINIRV_BUFFER_CACHE_COUNT; index++)
    {
        held[index] = buffer_read(256U + index);
        if (held[index] == 0)
        {
            test_fail("buffer_exhaustion");
        }
    }

    if (buffer_read(256U + MINIRV_BUFFER_CACHE_COUNT) != 0)
    {
        test_fail("buffer_exhaustion");
    }
    test_pass("buffer_exhaustion");

    for (index = 0U; index < MINIRV_BUFFER_CACHE_COUNT; index++)
    {
        buffer_release(held[index]);
    }

    test_puts("[TEST] duplicate release\n");
    buffer_release(held[0]);
    if (held[0]->busy != 0 || held[0]->reference_count != 0U)
    {
        test_fail("duplicate_release_safe");
    }

    again = buffer_read(256U);
    if (again == 0)
    {
        test_fail("duplicate_release_safe");
    }
    buffer_release(again);
    test_pass("duplicate_release_safe");
}

void run_standard_tests(void)
{
    const struct minirv_superblock *superblock;

    test_puts("[TEST] stage1 initialization\n");
    console_system_init();
    test_pass("console");

    superblock = initialize_storage();
    test_block_cache();
    test_bitmap_allocation();
    test_inode_data();
    test_directory_entries();
    test_path_resolution();
    test_file_objects();
    test_process_io_context();
    test_file_syscall_path();

    /* Cache 在 bitmap 写回验证中被重置，因此重新取得 superblock 指针。 */
    superblock = filesystem_get_superblock();
    if (superblock == 0)
    {
        test_fail("superblock_after_cache_reset");
    }

    test_block_bounds(superblock);
    test_buffer_exhaustion();
    test_console_input();
    test_pass("stage1_integration");
}

void run_persistence_test(void)
{
    const struct minirv_superblock *superblock;
    u32 allocated;
    i32 used;

    superblock = initialize_storage();
    used = bitmap_test(superblock->data_start + 1U);

    if (used == 0)
    {
        test_puts("[TEST] persistence phase 1\n");
        if (
            bitmap_alloc(&allocated) != MINIRV_OK ||
            allocated != superblock->data_start + 1U ||
            bitmap_flush() != MINIRV_OK)
        {
            test_fail("persistence_write");
        }
        test_pass("persistence_write");
        return;
    }

    if (used == 1)
    {
        test_puts("[TEST] persistence phase 2\n");
        test_pass("persistence_read");
        return;
    }

    test_fail("persistence_state");
}

void run_bitmap_exhaustion_test(void)
{
    const struct minirv_superblock *superblock;
    u32 allocated;
    u32 previous;
    u32 count;
    i32 result;

    superblock = initialize_storage();
    previous = 0U;
    count = 0U;

    test_puts("[TEST] bitmap exhaustion\n");
    for (;;)
    {
        result = bitmap_alloc(&allocated);
        if (result == MINIRV_ENOSPC)
        {
            break;
        }

        if (
            result != MINIRV_OK ||
            (count != 0U && allocated != previous + 1U) ||
            count > superblock->data_blocks)
        {
            test_fail("bitmap_enospc");
        }

        previous = allocated;
        count++;
    }

    if (count == 0U)
    {
        test_fail("bitmap_enospc");
    }
    test_pass("bitmap_enospc");
}

void kernel_test_main(void)
{
    uart_init_early();
    test_pass("uart");

#if defined(MINIRV_STAGE1_PERSISTENCE_TEST)
    run_persistence_test();
#elif defined(MINIRV_STAGE1_EXHAUSTION_TEST)
    run_bitmap_exhaustion_test();
#else
    run_standard_tests();
#endif

    for (;;)
    {
    }
}
