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

.PHONY: all console uart usercopy mkfs io clean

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

mkfs: test_mkfs.o ../../build/mkfs
	$(CC) $(CFLAGS_TEST) -o test-mkfs test_mkfs.o
	./test-mkfs ../../build/mkfs

io: console uart usercopy
	@echo "=== All I/O tests passed ==="

# ---- 生产代码以测试模式编译 ----

../../kernel/io/uart/uart.o: ../../kernel/io/uart/uart.c
	$(CC) $(CFLAGS_TEST) $(TEST_PREAMBLE) -c -o $@ $<

../../kernel/io/console/console.o: ../../kernel/io/console/console.c
	$(CC) $(CFLAGS_TEST) $(TEST_PREAMBLE) -c -o $@ $<

../../build/mkfs:
	$(MAKE) -C ../.. mkfs

# ---- Mock / 测试对象 ----

mocks/%.o: mocks/%.c
	$(CC) $(CFLAGS_TEST) -c -o $@ $<

test_%.o: test_%.c test_utils.h
	$(CC) $(CFLAGS_TEST) -c -o $@ $<

# ---- 清理 ----

clean:
	rm -f test-console test-uart test-usercopy test-mkfs
	rm -f $(MOCK_OBJS) $(PROD_OBJS) test_console.o test_uart.o test_usercopy.o test_mkfs.o
