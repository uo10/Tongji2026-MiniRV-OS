#include "exec_vfs_double.h"
#include "../../../include/api/io/filesystem.h"
#include "../../../include/base/constants.h"
#include "../../../include/base/error.h"

#define EXEC_TEST_ELF_IDENT_SIZE 16U
#define EXEC_TEST_TEXT_OFFSET 0x1000ULL
#define EXEC_TEST_DATA_OFFSET 0x2000ULL
#define EXEC_TEST_TEXT_ADDRESS 0x10000ULL
#define EXEC_TEST_DATA_ADDRESS 0x12000ULL
#define EXEC_TEST_DATA_SIZE 16ULL

enum exec_test_file_kind {
  EXEC_TEST_FILE_GOOD = 1,
  EXEC_TEST_FILE_BAD_MAGIC,
  EXEC_TEST_FILE_TRUNCATED,
  EXEC_TEST_FILE_OVERLAP,
  EXEC_TEST_FILE_ZERO_PAGE,
  EXEC_TEST_FILE_BAD_MACHINE,
  EXEC_TEST_FILE_BAD_ENTRY,
  EXEC_TEST_FILE_IO_ERROR
};

struct exec_test_elf_header {
  u8 identification[EXEC_TEST_ELF_IDENT_SIZE];
  u16 type;
  u16 machine;
  u32 version;
  u64 entry;
  u64 program_header_offset;
  u64 section_header_offset;
  u32 flags;
  u16 header_size;
  u16 program_header_size;
  u16 program_header_count;
  u16 section_header_size;
  u16 section_header_count;
  u16 section_name_index;
};

struct exec_test_program_header {
  u32 type;
  u32 flags;
  u64 offset;
  u64 virtual_address;
  u64 physical_address;
  u64 file_size;
  u64 memory_size;
  u64 alignment;
};

struct vfs_file {
  u32 kind;
  u32 open;
};

extern void exec_test_target_program_start(void);
extern void exec_test_target_program_end(void);

static struct vfs_file exec_test_file;
static volatile u64 exec_vfs_opens;
static volatile u64 exec_vfs_closes;
static volatile u64 exec_vfs_live;
static volatile u64 exec_vfs_errors;
static volatile u64 exec_vfs_fail_read;

static const u8 exec_test_data[EXEC_TEST_DATA_SIZE] = {
    0x88, 0x77, 0x66, 0x55,
    0x44, 0x33, 0x22, 0x11,
    0x11, 0x22, 0x33, 0x44,
    0x55, 0x66, 0x77, 0x88};

_Static_assert(sizeof(struct exec_test_elf_header) == 64,
               "test ELF header size mismatch");
_Static_assert(sizeof(struct exec_test_program_header) == 56,
               "test program header size mismatch");

static int strings_equal(const char *left,
                         const char *right)
{
  usize index = 0;

  while (left[index] == right[index]) {
    if (left[index] == '\0') {
      return 1;
    }
    ++index;
  }
  return 0;
}

static u64 target_program_size(void)
{
  return (vaddr_t)exec_test_target_program_end -
         (vaddr_t)exec_test_target_program_start;
}

static void clear_bytes(void *buffer, usize length)
{
  usize index;

  for (index = 0; index < length; ++index) {
    ((u8 *)buffer)[index] = 0;
  }
}

static void build_header(
    u32 kind,
    struct exec_test_elf_header *header)
{
  clear_bytes(header, sizeof(*header));
  header->identification[0] = 0x7fU;
  header->identification[1] = 'E';
  header->identification[2] = 'L';
  header->identification[3] = 'F';
  header->identification[4] = 2;
  header->identification[5] = 1;
  header->identification[6] = 1;
  header->type = 2;
  header->machine = 243;
  header->version = 1;
  header->entry = EXEC_TEST_TEXT_ADDRESS;
  header->program_header_offset = sizeof(*header);
  header->header_size = sizeof(*header);
  header->program_header_size =
      sizeof(struct exec_test_program_header);
  header->program_header_count = 2;

  if (kind == EXEC_TEST_FILE_BAD_MAGIC) {
    header->identification[0] = 0;
  } else if (kind == EXEC_TEST_FILE_BAD_MACHINE) {
    header->machine = 62;
  } else if (kind == EXEC_TEST_FILE_BAD_ENTRY) {
    header->entry = EXEC_TEST_DATA_ADDRESS;
  }
}

static void build_program_header(
    u32 kind,
    u32 index,
    struct exec_test_program_header *header)
{
  clear_bytes(header, sizeof(*header));
  header->type = 1;
  header->alignment = MINIRV_PAGE_SIZE;

  if (index == 0) {
    header->flags = 5;
    header->offset = EXEC_TEST_TEXT_OFFSET;
    header->virtual_address =
        kind == EXEC_TEST_FILE_ZERO_PAGE
            ? 0
            : EXEC_TEST_TEXT_ADDRESS;
    header->physical_address = header->virtual_address;
    header->file_size = target_program_size();
    header->memory_size = header->file_size;
  } else {
    header->flags = 6;
    header->offset = EXEC_TEST_DATA_OFFSET;
    header->virtual_address =
        kind == EXEC_TEST_FILE_OVERLAP
            ? EXEC_TEST_TEXT_ADDRESS
            : EXEC_TEST_DATA_ADDRESS;
    header->physical_address = header->virtual_address;
    header->file_size = EXEC_TEST_DATA_SIZE;
    header->memory_size = MINIRV_PAGE_SIZE;
  }
}

static void copy_overlap(u8 *destination,
                         u64 request_offset,
                         usize request_length,
                         const u8 *source,
                         u64 source_offset,
                         usize source_length)
{
  u64 request_end = request_offset + request_length;
  u64 source_end = source_offset + source_length;
  u64 start = request_offset > source_offset
                  ? request_offset
                  : source_offset;
  u64 end = request_end < source_end
                ? request_end
                : source_end;
  u64 position;

  if (start >= end) {
    return;
  }

  for (position = start; position < end; ++position) {
    destination[position - request_offset] =
        source[position - source_offset];
  }
}

void exec_test_vfs_reset(void)
{
  exec_test_file.kind = 0;
  exec_test_file.open = 0;
  exec_vfs_opens = 0;
  exec_vfs_closes = 0;
  exec_vfs_live = 0;
  exec_vfs_errors = 0;
  exec_vfs_fail_read = 0;
}

void exec_test_vfs_fail_next_read(void)
{
  exec_vfs_fail_read = 1;
}

i32 vfs_open_kernel(const char *path,
                    struct vfs_file **result)
{
  u32 kind = 0;

  if (path == (const char *)0 ||
      result == (struct vfs_file **)0 ||
      exec_test_file.open != 0) {
    return MINIRV_EINVAL;
  }

  if (strings_equal(path, "/exec-good") != 0 ||
      strings_equal(path, "/init") != 0) {
    kind = EXEC_TEST_FILE_GOOD;
  } else if (strings_equal(path, "/exec-bad-magic") != 0) {
    kind = EXEC_TEST_FILE_BAD_MAGIC;
  } else if (strings_equal(path, "/exec-truncated") != 0) {
    kind = EXEC_TEST_FILE_TRUNCATED;
  } else if (strings_equal(path, "/exec-overlap") != 0) {
    kind = EXEC_TEST_FILE_OVERLAP;
  } else if (strings_equal(path, "/exec-zero-page") != 0) {
    kind = EXEC_TEST_FILE_ZERO_PAGE;
  } else if (strings_equal(path, "/exec-bad-machine") != 0) {
    kind = EXEC_TEST_FILE_BAD_MACHINE;
  } else if (strings_equal(path, "/exec-bad-entry") != 0) {
    kind = EXEC_TEST_FILE_BAD_ENTRY;
  } else if (strings_equal(path, "/exec-io-error") != 0) {
    kind = EXEC_TEST_FILE_IO_ERROR;
  } else {
    return MINIRV_ENOENT;
  }

  if (target_program_size() == 0 ||
      target_program_size() > MINIRV_PAGE_SIZE) {
    ++exec_vfs_errors;
    return MINIRV_EINVAL;
  }

  exec_test_file.kind = kind;
  exec_test_file.open = 1;
  ++exec_vfs_opens;
  ++exec_vfs_live;
  *result = &exec_test_file;
  return MINIRV_OK;
}

isize vfs_read_at(struct vfs_file *file,
                  void *kernel_buffer,
                  usize length,
                  u64 offset)
{
  struct exec_test_elf_header elf_header;
  struct exec_test_program_header program_headers[2];
  u64 file_size = EXEC_TEST_DATA_OFFSET +
                  EXEC_TEST_DATA_SIZE;
  usize actual_length = length;
  u8 *destination = (u8 *)kernel_buffer;

  if (file != &exec_test_file ||
      file->open == 0 ||
      (kernel_buffer == (void *)0 && length != 0)) {
    ++exec_vfs_errors;
    return MINIRV_EINVAL;
  }

  if (exec_vfs_fail_read != 0) {
    exec_vfs_fail_read = 0;
    return MINIRV_EIO;
  }

  if (file->kind == EXEC_TEST_FILE_TRUNCATED &&
      offset >= sizeof(elf_header)) {
    return 0;
  }
  if (file->kind == EXEC_TEST_FILE_IO_ERROR &&
      offset >= EXEC_TEST_TEXT_OFFSET) {
    return MINIRV_EIO;
  }
  if (offset >= file_size) {
    return 0;
  }
  if (actual_length > file_size - offset) {
    actual_length = (usize)(file_size - offset);
  }

  build_header(file->kind, &elf_header);
  build_program_header(
      file->kind, 0, &program_headers[0]);
  build_program_header(
      file->kind, 1, &program_headers[1]);
  clear_bytes(destination, actual_length);
  copy_overlap(
      destination,
      offset,
      actual_length,
      (const u8 *)&elf_header,
      0,
      sizeof(elf_header));
  copy_overlap(
      destination,
      offset,
      actual_length,
      (const u8 *)program_headers,
      sizeof(elf_header),
      sizeof(program_headers));
  copy_overlap(
      destination,
      offset,
      actual_length,
      (const u8 *)(vaddr_t)exec_test_target_program_start,
      EXEC_TEST_TEXT_OFFSET,
      (usize)target_program_size());
  copy_overlap(
      destination,
      offset,
      actual_length,
      exec_test_data,
      EXEC_TEST_DATA_OFFSET,
      EXEC_TEST_DATA_SIZE);
  return (isize)actual_length;
}

void vfs_close_kernel(struct vfs_file *file)
{
  if (file != &exec_test_file || file->open == 0) {
    ++exec_vfs_errors;
    return;
  }

  file->open = 0;
  ++exec_vfs_closes;
  --exec_vfs_live;
}

u64 exec_test_vfs_open_count(void)
{
  return exec_vfs_opens;
}

u64 exec_test_vfs_close_count(void)
{
  return exec_vfs_closes;
}

u64 exec_test_vfs_live_count(void)
{
  return exec_vfs_live;
}

u64 exec_test_vfs_error_count(void)
{
  return exec_vfs_errors;
}
