CC ?= cc

# 从 tests/host/ 向上两级到仓库根目录，供 kernel 下的 #include 使用
CFLAGS_TEST := -std=c11 -Wall -Wextra -Werror \
	-DMINIRV_TEST -D_POSIX_C_SOURCE=200809L -I ../..

# Host 测试尽量启用 sanitizer；若平台不支持可注释或设置 SANITIZE=0
SANITIZE ?= 1
ifeq ($(SANITIZE),1)
CFLAGS_TEST += -fsanitize=address,undefined
endif

# 强制包含 mock_spinlock.h，为生产代码提供完整的 struct spinlock 定义
TEST_PREAMBLE := -include mocks/mock_spinlock.h

MOCK_OBJS := mocks/mock_spinlock.o \
             mocks/mock_process.o \
             mocks/mock_usercopy.o \
             mocks/mock_uart_mmio.o

PROD_OBJS  := ../../kernel/io/uart/uart.o \
              ../../kernel/io/console/console.o

JOURNAL_OBJ := ../../build/host/journal.o

BUFFER_CACHE_OBJS := mocks/mock_spinlock.o \
	                 mocks/mock_block_device.o \
	                 ../../build/host/buffer_cache.o \
	                 test_buffer_cache.o

FS_JOURNAL_OBJS := mocks/mock_spinlock.o \
	                 mocks/mock_block_device.o \
	                 ../../build/host/buffer_cache.o \
	                 $(JOURNAL_OBJ) \
	                 test_fs_journal.o

BITMAP_OBJS := mocks/mock_spinlock.o \
	           mocks/mock_block_device.o \
	           mocks/mock_superblock.o \
	           ../../build/host/buffer_cache.o \
	           $(JOURNAL_OBJ) \
	           ../../build/host/bitmap.o \
	           test_bitmap.o

INODE_OBJS := mocks/mock_spinlock.o \
	          mocks/mock_block_device.o \
	          mocks/mock_superblock.o \
	          ../../build/host/buffer_cache.o \
	          $(JOURNAL_OBJ) \
	          ../../build/host/bitmap.o \
	          ../../build/host/inode.o \
	          test_inode.o

DIRECTORY_OBJS := mocks/mock_spinlock.o \
	              mocks/mock_block_device.o \
	              mocks/mock_superblock.o \
	              ../../build/host/buffer_cache.o \
	              $(JOURNAL_OBJ) \
	              ../../build/host/bitmap.o \
	              ../../build/host/inode.o \
	              ../../build/host/directory.o \
	              test_directory.o

PATH_OBJS := mocks/mock_spinlock.o \
	         mocks/mock_block_device.o \
	         mocks/mock_superblock.o \
	         ../../build/host/buffer_cache.o \
	         $(JOURNAL_OBJ) \
	         ../../build/host/bitmap.o \
	         ../../build/host/inode.o \
	         ../../build/host/directory.o \
	         ../../build/host/path.o \
	         test_path.o

FILE_OBJECT_OBJS := $(MOCK_OBJS) \
	$(PROD_OBJS) \
	mocks/mock_block_device.o \
	mocks/mock_superblock.o \
	../../build/host/buffer_cache.o \
	$(JOURNAL_OBJ) \
	../../build/host/bitmap.o \
	../../build/host/inode.o \
	../../build/host/directory.o \
	../../build/host/path.o \
	../../build/host/pipe.o \
	../../build/host/file.o \
	../../build/host/namespace.o \
	test_file.o

PROCESS_IO_OBJS := $(MOCK_OBJS) \
	mocks/mock_memory.o \
	$(PROD_OBJS) \
	mocks/mock_block_device.o \
	mocks/mock_superblock.o \
	../../build/host/buffer_cache.o \
	$(JOURNAL_OBJ) \
	../../build/host/bitmap.o \
	../../build/host/inode.o \
	../../build/host/directory.o \
	../../build/host/path.o \
	../../build/host/pipe.o \
	../../build/host/file.o \
	../../build/host/namespace.o \
	../../build/host/process_io.o \
	test_process_io.o

FILE_SYSCALL_OBJS := $(MOCK_OBJS) \
	mocks/mock_memory.o \
	mocks/mock_syscall.o \
	$(PROD_OBJS) \
	mocks/mock_block_device.o \
	mocks/mock_superblock.o \
	../../build/host/buffer_cache.o \
	$(JOURNAL_OBJ) \
	../../build/host/bitmap.o \
	../../build/host/inode.o \
	../../build/host/directory.o \
	../../build/host/path.o \
	../../build/host/pipe.o \
	../../build/host/file.o \
	../../build/host/namespace.o \
	../../build/host/process_io.o \
	../../build/host/file_syscalls.o \
	test_file_syscalls.o

.PHONY: all console uart usercopy buffer-cache fs-journal bitmap inode directory path file-objects process-io file-syscalls user-runtime user-syscall user-ls user-shell-parser mkfs io clean

all: io

console: $(MOCK_OBJS) $(PROD_OBJS) test_console.o
	$(CC) $(CFLAGS_TEST) -o test-console $^
	./test-console

uart: $(MOCK_OBJS) $(PROD_OBJS) test_uart.o
	$(CC) $(CFLAGS_TEST) -o test-uart $^
	./test-uart

usercopy: $(MOCK_OBJS) $(PROD_OBJS) test_usercopy.o
	$(CC) $(CFLAGS_TEST) -o test-usercopy $^
	./test-usercopy

buffer-cache: $(BUFFER_CACHE_OBJS)
	$(CC) $(CFLAGS_TEST) -o test-buffer-cache $^
	./test-buffer-cache

fs-journal: $(FS_JOURNAL_OBJS)
	$(CC) $(CFLAGS_TEST) -o test-fs-journal $^
	./test-fs-journal

bitmap: $(BITMAP_OBJS)
	$(CC) $(CFLAGS_TEST) -o test-bitmap $^
	./test-bitmap

inode: $(INODE_OBJS)
	$(CC) $(CFLAGS_TEST) -o test-inode $^
	./test-inode

directory: $(DIRECTORY_OBJS)
	$(CC) $(CFLAGS_TEST) -o test-directory $^
	./test-directory

path: $(PATH_OBJS)
	$(CC) $(CFLAGS_TEST) -o test-path $^
	./test-path

file-objects: $(FILE_OBJECT_OBJS)
	$(CC) $(CFLAGS_TEST) -o test-file-objects $^
	./test-file-objects

process-io: $(PROCESS_IO_OBJS)
	$(CC) $(CFLAGS_TEST) -o test-process-io $^
	./test-process-io

file-syscalls: $(FILE_SYSCALL_OBJS)
	$(CC) $(CFLAGS_TEST) -o test-file-syscalls $^
	./test-file-syscalls

user-runtime: ../../build/host/user_string.o \
		../../build/host/user_io.o test_user_runtime.o
	$(CC) $(CFLAGS_TEST) -o test-user-runtime $^
	./test-user-runtime

user-syscall: ../../build/host/user_syscall.o test_user_syscall.o
	$(CC) $(CFLAGS_TEST) -o test-user-syscall $^
	./test-user-syscall

user-ls: ../../build/host/user_ls.o test_ls.o
	$(CC) $(CFLAGS_TEST) -o test-ls $^
	./test-ls

user-shell-parser: ../../build/host/shell_parse.o test_shell_parse.o
	$(CC) $(CFLAGS_TEST) -o test-shell-parser $^
	./test-shell-parser

mkfs: test_mkfs.o ../../build/mkfs
	$(CC) $(CFLAGS_TEST) -o test-mkfs test_mkfs.o
	./test-mkfs ../../build/mkfs

io: console uart usercopy buffer-cache fs-journal bitmap inode directory path file-objects process-io file-syscalls
	@echo "=== All I/O tests passed ==="

# ---- 生产代码以测试模式编译 ----

../../kernel/io/uart/uart.o: ../../kernel/io/uart/uart.c mocks/mock_spinlock.h
	$(CC) $(CFLAGS_TEST) $(TEST_PREAMBLE) -c -o $@ $<

../../kernel/io/console/console.o: ../../kernel/io/console/console.c \
		mocks/mock_spinlock.h
	$(CC) $(CFLAGS_TEST) $(TEST_PREAMBLE) -c -o $@ $<

../../build/host/buffer_cache.o: ../../kernel/io/buffer_cache/buffer_cache.c \
		../../kernel/io/buffer_cache/buffer_cache_internal.h \
		mocks/mock_spinlock.h
	mkdir -p ../../build/host
	$(CC) $(CFLAGS_TEST) $(TEST_PREAMBLE) -c -o $@ $<

../../build/host/journal.o: ../../kernel/io/fs_journal/journal.c \
		../../kernel/io/fs_journal/journal_internal.h \
		../../kernel/io/buffer_cache/buffer_cache_internal.h \
		mocks/mock_spinlock.h
	mkdir -p ../../build/host
	$(CC) $(CFLAGS_TEST) -DMINIRV_JOURNAL_TEST_BYPASS \
		$(TEST_PREAMBLE) -c -o $@ $<

../../build/host/bitmap.o: ../../kernel/io/filesystem/bitmap.c \
		../../kernel/io/filesystem/bitmap_internal.h \
		../../kernel/io/filesystem/superblock_internal.h \
		mocks/mock_spinlock.h
	mkdir -p ../../build/host
	$(CC) $(CFLAGS_TEST) $(TEST_PREAMBLE) -c -o $@ $<

../../build/host/inode.o: ../../kernel/io/filesystem/inode.c \
		../../kernel/io/filesystem/inode_internal.h \
		../../kernel/io/filesystem/bitmap_internal.h \
		../../kernel/io/filesystem/superblock_internal.h \
		mocks/mock_spinlock.h
	mkdir -p ../../build/host
	$(CC) $(CFLAGS_TEST) $(TEST_PREAMBLE) -c -o $@ $<

../../build/host/directory.o: ../../kernel/io/filesystem/directory.c \
		../../kernel/io/filesystem/directory_internal.h \
		../../kernel/io/filesystem/inode_internal.h \
		../../kernel/io/filesystem/superblock_internal.h \
		mocks/mock_spinlock.h
	mkdir -p ../../build/host
	$(CC) $(CFLAGS_TEST) $(TEST_PREAMBLE) -c -o $@ $<

../../build/host/path.o: ../../kernel/io/filesystem/path.c \
		../../kernel/io/filesystem/path_internal.h \
		../../kernel/io/filesystem/directory_internal.h \
		../../kernel/io/filesystem/inode_internal.h \
		mocks/mock_spinlock.h
	mkdir -p ../../build/host
	$(CC) $(CFLAGS_TEST) $(TEST_PREAMBLE) -c -o $@ $<

../../build/host/pipe.o: ../../kernel/io/filesystem/pipe.c \
		../../kernel/io/filesystem/pipe_internal.h mocks/mock_spinlock.h
	mkdir -p ../../build/host
	$(CC) $(CFLAGS_TEST) $(TEST_PREAMBLE) -c -o $@ $<

../../build/host/file.o: ../../kernel/io/filesystem/file.c \
		../../kernel/io/filesystem/file_internal.h \
		../../kernel/io/filesystem/namespace_internal.h \
		../../kernel/io/filesystem/pipe_internal.h mocks/mock_spinlock.h
	mkdir -p ../../build/host
	$(CC) $(CFLAGS_TEST) $(TEST_PREAMBLE) -c -o $@ $<

../../build/host/namespace.o: ../../kernel/io/filesystem/namespace.c \
		../../kernel/io/filesystem/namespace_internal.h \
		../../kernel/io/filesystem/file_internal.h mocks/mock_spinlock.h
	mkdir -p ../../build/host
	$(CC) $(CFLAGS_TEST) $(TEST_PREAMBLE) -c -o $@ $<

../../build/host/process_io.o: ../../kernel/io/process_io/process_io.c \
		../../kernel/io/process_io/process_io_internal.h \
		../../kernel/io/filesystem/file_internal.h mocks/mock_spinlock.h
	mkdir -p ../../build/host
	$(CC) $(CFLAGS_TEST) $(TEST_PREAMBLE) -c -o $@ $<

../../build/host/file_syscalls.o: ../../kernel/io/file_syscalls/file_syscalls.c \
		../../kernel/include/api/io/file_syscalls.h \
		../../kernel/io/process_io/process_io_internal.h mocks/mock_spinlock.h
	mkdir -p ../../build/host
	$(CC) $(CFLAGS_TEST) $(TEST_PREAMBLE) -c -o $@ $<

../../build/host/user_string.o: ../../user/lib/string.c \
		../../user/include/runtime.h
	mkdir -p ../../build/host
	$(CC) $(CFLAGS_TEST) -c -o $@ $<

../../build/host/user_io.o: ../../user/lib/io.c ../../user/include/runtime.h
	mkdir -p ../../build/host
	$(CC) $(CFLAGS_TEST) -c -o $@ $<

../../build/host/user_syscall.o: ../../user/lib/syscall.c \
		../../user/include/runtime.h ../../user/include/syscall_ids.h
	mkdir -p ../../build/host
	$(CC) $(CFLAGS_TEST) -c -o $@ $<

../../build/host/user_ls.o: ../../user/programs/ls.c \
		../../user/include/runtime.h ../../user/include/file.h
	mkdir -p ../../build/host
	$(CC) $(CFLAGS_TEST) -Dmain=minirv_ls_main -c -o $@ $<

../../build/host/shell_parse.o: ../../user/programs/shell_parse.c \
		../../user/programs/shell_parse.h ../../user/include/limits.h
	mkdir -p ../../build/host
	$(CC) $(CFLAGS_TEST) -c -o $@ $<

../../build/mkfs:
	$(MAKE) -C ../.. mkfs

# ---- Mock / 测试对象 ----

mocks/%.o: mocks/%.c
	$(CC) $(CFLAGS_TEST) -c -o $@ $<

mocks/mock_block_device.o: mocks/mock_block_device.c mocks/mock_block_device.h \
		mocks/mock_spinlock.h
	$(CC) $(CFLAGS_TEST) $(TEST_PREAMBLE) -c -o $@ $<

test_buffer_cache.o: test_buffer_cache.c test_utils.h mocks/mock_block_device.h
	$(CC) $(CFLAGS_TEST) $(TEST_PREAMBLE) -c -o $@ $<

test_bitmap.o: test_bitmap.c test_utils.h mocks/mock_block_device.h \
		mocks/mock_superblock.h
	$(CC) $(CFLAGS_TEST) $(TEST_PREAMBLE) -c -o $@ $<

test_inode.o: test_inode.c test_utils.h mocks/mock_block_device.h \
		mocks/mock_superblock.h
	$(CC) $(CFLAGS_TEST) $(TEST_PREAMBLE) -c -o $@ $<

test_directory.o: test_directory.c test_utils.h mocks/mock_block_device.h \
		mocks/mock_superblock.h
	$(CC) $(CFLAGS_TEST) $(TEST_PREAMBLE) -c -o $@ $<

test_path.o: test_path.c test_utils.h mocks/mock_block_device.h \
		mocks/mock_superblock.h
	$(CC) $(CFLAGS_TEST) $(TEST_PREAMBLE) -c -o $@ $<

test_file.o: test_file.c test_utils.h mocks/mock_block_device.h \
		mocks/mock_superblock.h mocks/mock_uart_mmio.h
	$(CC) $(CFLAGS_TEST) $(TEST_PREAMBLE) -c -o $@ $<

test_process_io.o: test_process_io.c test_utils.h mocks/mock_memory.h \
		mocks/mock_superblock.h
	$(CC) $(CFLAGS_TEST) $(TEST_PREAMBLE) -c -o $@ $<

test_file_syscalls.o: test_file_syscalls.c test_utils.h mocks/mock_memory.h \
		mocks/mock_syscall.h mocks/mock_superblock.h
	$(CC) $(CFLAGS_TEST) $(TEST_PREAMBLE) -c -o $@ $<

test_fs_journal.o: test_fs_journal.c test_utils.h \
		mocks/mock_block_device.h \
		../../kernel/io/fs_journal/journal_internal.h
	$(CC) $(CFLAGS_TEST) $(TEST_PREAMBLE) -c -o $@ $<

test_%.o: test_%.c test_utils.h
	$(CC) $(CFLAGS_TEST) -c -o $@ $<

# ---- 清理 ----

clean:
	rm -f test-console test-uart test-usercopy test-buffer-cache test-fs-journal test-bitmap \
		test-inode test-directory test-path test-file-objects \
		test-process-io test-file-syscalls test-user-runtime \
		test-user-syscall test-ls test-shell-parser test-mkfs
	rm -f $(MOCK_OBJS) mocks/mock_block_device.o mocks/mock_superblock.o \
		mocks/mock_memory.o mocks/mock_syscall.o \
		$(PROD_OBJS) ../../build/host/buffer_cache.o \
		$(JOURNAL_OBJ) \
		../../build/host/bitmap.o ../../build/host/inode.o \
		../../build/host/directory.o ../../build/host/path.o \
		../../build/host/pipe.o ../../build/host/file.o \
		../../build/host/namespace.o \
		../../build/host/process_io.o ../../build/host/file_syscalls.o \
		../../build/host/user_string.o ../../build/host/user_io.o \
		../../build/host/user_syscall.o ../../build/host/user_ls.o \
		../../build/host/shell_parse.o \
		test_console.o test_uart.o \
		test_usercopy.o test_buffer_cache.o test_fs_journal.o test_bitmap.o test_mkfs.o
	rm -f test_inode.o test_directory.o test_path.o test_file.o \
		test_process_io.o test_file_syscalls.o test_user_runtime.o \
		test_user_syscall.o test_ls.o test_shell_parse.o
