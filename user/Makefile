RISCV_PREFIX ?= riscv64-unknown-elf-
CC := $(RISCV_PREFIX)gcc
AR := $(RISCV_PREFIX)ar
READELF := $(RISCV_PREFIX)readelf
NM := $(RISCV_PREFIX)nm
OBJDUMP := $(RISCV_PREFIX)objdump

ROOT_DIR := ..
BUILD_DIR ?= $(ROOT_DIR)/build/user

CPPFLAGS := -Iinclude
CFLAGS := -std=c11 -Wall -Wextra -Werror \
	-march=rv64imac -mabi=lp64 -mcmodel=medany \
	-ffreestanding -nostdlib -fno-builtin -fno-pic \
	-msmall-data-limit=0 -ffunction-sections -fdata-sections
ASFLAGS := -march=rv64imac -mabi=lp64 -mcmodel=medany
LDFLAGS := -static -nostdlib -T user.ld \
	-Wl,--build-id=none -Wl,--gc-sections

START_OBJECT := $(BUILD_DIR)/start.o
LIB_OBJECTS := $(BUILD_DIR)/syscall_asm.o \
	$(BUILD_DIR)/syscall.o \
	$(BUILD_DIR)/string.o \
	$(BUILD_DIR)/io.o
LIBRARY := $(BUILD_DIR)/libminirv.a
RUNTIME_TEST := $(BUILD_DIR)/runtime-link-test.elf
PROGRAM_NAMES := init sh echo cat mkdir rm ls
PROGRAM_ELFS := $(addprefix $(BUILD_DIR)/,$(addsuffix .elf,$(PROGRAM_NAMES)))

.PHONY: all runtime programs check clean

all: programs

runtime: $(LIBRARY) $(RUNTIME_TEST)

programs: runtime $(PROGRAM_ELFS)

check: runtime
	$(READELF) -h $(RUNTIME_TEST)
	$(NM) -u $(RUNTIME_TEST)
	$(OBJDUMP) -d $(RUNTIME_TEST)

$(BUILD_DIR):
	mkdir -p $@

$(BUILD_DIR)/start.o: lib/start.S | $(BUILD_DIR)
	$(CC) $(ASFLAGS) -c -o $@ $<

$(BUILD_DIR)/syscall_asm.o: lib/syscall.S | $(BUILD_DIR)
	$(CC) $(ASFLAGS) -c -o $@ $<

$(BUILD_DIR)/%.o: lib/%.c include/runtime.h include/file.h \
		include/syscall_ids.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

$(LIBRARY): $(LIB_OBJECTS)
	$(AR) rcs $@ $^

$(BUILD_DIR)/runtime_link_test.o: tests/runtime_link_test.c \
		include/runtime.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

$(RUNTIME_TEST): $(START_OBJECT) $(BUILD_DIR)/runtime_link_test.o $(LIBRARY) user.ld
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ \
		$(START_OBJECT) $(BUILD_DIR)/runtime_link_test.o $(LIBRARY)

$(BUILD_DIR)/shell_parse.o: programs/shell_parse.c programs/shell_parse.h \
		include/limits.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

$(BUILD_DIR)/sh.o: programs/sh.c programs/shell_parse.h \
		include/runtime.h include/limits.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

$(BUILD_DIR)/%.o: programs/%.c include/runtime.h include/file.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

$(BUILD_DIR)/sh.elf: $(START_OBJECT) $(BUILD_DIR)/sh.o \
		$(BUILD_DIR)/shell_parse.o $(LIBRARY) user.ld
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ \
		$(START_OBJECT) $(BUILD_DIR)/sh.o $(BUILD_DIR)/shell_parse.o $(LIBRARY)

$(BUILD_DIR)/%.elf: $(START_OBJECT) $(BUILD_DIR)/%.o $(LIBRARY) user.ld
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ \
		$(START_OBJECT) $(BUILD_DIR)/$*.o $(LIBRARY)

clean:
	rm -rf $(BUILD_DIR)
