#include "exec_internal.h"
#include "process_internal.h"
#include "../../include/api/core/memory.h"
#include "../../include/api/core/process.h"
#include "../../include/api/core/syscall.h"
#include "../../include/api/core/usercopy.h"
#include "../../include/api/io/filesystem.h"
#include "../../include/base/constants.h"
#include "../../include/base/error.h"
#include "../arch/riscv/csr.h"
#include "../sync/sync_internal.h"
#include "../trap/user_trap_internal.h"
#include "../vm/vm_internal.h"
#include "../../../user/include/limits.h"

#define ELF_IDENT_SIZE 16U
#define ELF_CLASS_64 2U
#define ELF_DATA_LITTLE_ENDIAN 1U
#define ELF_IDENT_VERSION 1U
#define ELF_TYPE_EXECUTABLE 2U
#define ELF_MACHINE_RISCV 243U
#define ELF_VERSION_CURRENT 1U
#define ELF_PROGRAM_LOAD 1U
#define ELF_FLAG_EXECUTE 1U
#define ELF_FLAG_WRITE 2U
#define ELF_FLAG_READ 4U

#define EXEC_MAX_PROGRAM_HEADERS 32U
#define EXEC_STACK_TOP VM_USER_ADDRESS_LIMIT
#define EXEC_STACK_BASE \
  (EXEC_STACK_TOP - MINIRV_PAGE_SIZE)
#define EXEC_GUARD_BASE \
  (EXEC_STACK_BASE - MINIRV_PAGE_SIZE)

struct elf64_header {
  u8 identification[ELF_IDENT_SIZE];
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

struct elf64_program_header {
  u32 type;
  u32 flags;
  u64 offset;
  u64 virtual_address;
  u64 physical_address;
  u64 file_size;
  u64 memory_size;
  u64 alignment;
};

struct exec_arguments {
  u32 count;
  usize offsets[MINIRV_USER_MAX_ARGUMENTS];
  usize lengths[MINIRV_USER_MAX_ARGUMENTS];
};

_Static_assert(sizeof(struct elf64_header) == 64,
               "ELF64 header size mismatch");
_Static_assert(sizeof(struct elf64_program_header) == 56,
               "ELF64 program header size mismatch");

__attribute__((noreturn))
static void exec_fail_stop(void)
{
  (void)riscv_interrupt_disable();

  for (;;) {
    riscv_wait_for_interrupt();
  }
}

static int add_overflow(u64 first, u64 second,
                        u64 *result)
{
  *result = first + second;
  return *result < first;
}

static int multiply_overflow(u64 first, u64 second,
                             u64 *result)
{
  if (first != 0 && second > (~0ULL / first)) {
    return 1;
  }

  *result = first * second;
  return 0;
}

static u64 align_down(u64 value, u64 alignment)
{
  return value & ~(alignment - 1ULL);
}

static int align_up(u64 value, u64 alignment,
                    u64 *result)
{
  u64 adjusted;

  if (add_overflow(
          value, alignment - 1ULL, &adjusted) != 0) {
    return 0;
  }

  *result = align_down(adjusted, alignment);
  return 1;
}

static i32 read_exact(struct vfs_file *file,
                      void *buffer,
                      usize length,
                      u64 offset)
{
  isize result = vfs_read_at(
      file, buffer, length, offset);

  if (result < 0) {
    return (i32)result;
  }
  if ((usize)result != length) {
    return MINIRV_EIO;
  }

  return MINIRV_OK;
}

static i32 validate_elf_header(
    const struct elf64_header *header)
{
  u64 program_header_bytes;
  u64 program_header_end;

  if (header->identification[0] != 0x7fU ||
      header->identification[1] != 'E' ||
      header->identification[2] != 'L' ||
      header->identification[3] != 'F' ||
      header->identification[4] != ELF_CLASS_64 ||
      header->identification[5] !=
          ELF_DATA_LITTLE_ENDIAN ||
      header->identification[6] != ELF_IDENT_VERSION ||
      header->type != ELF_TYPE_EXECUTABLE ||
      header->machine != ELF_MACHINE_RISCV ||
      header->version != ELF_VERSION_CURRENT ||
      header->header_size != sizeof(*header) ||
      header->program_header_size !=
          sizeof(struct elf64_program_header) ||
      header->program_header_count == 0 ||
      header->program_header_count >
          EXEC_MAX_PROGRAM_HEADERS ||
      header->entry < MINIRV_PAGE_SIZE ||
      header->entry >= EXEC_GUARD_BASE ||
      (header->entry & 1ULL) != 0) {
    return MINIRV_EINVAL;
  }

  if (multiply_overflow(
          header->program_header_count,
          header->program_header_size,
          &program_header_bytes) != 0 ||
      header->program_header_offset < sizeof(*header) ||
      add_overflow(
          header->program_header_offset,
          program_header_bytes,
          &program_header_end) != 0 ||
      program_header_end < sizeof(*header)) {
    return MINIRV_EINVAL;
  }

  return MINIRV_OK;
}

static i32 segment_permissions(u32 flags,
                               u64 *permissions)
{
  u64 result = 0;

  if (permissions == (u64 *)0 ||
      (flags & ~(ELF_FLAG_READ |
                 ELF_FLAG_WRITE |
                 ELF_FLAG_EXECUTE)) != 0 ||
      ((flags & ELF_FLAG_WRITE) != 0 &&
       (flags & ELF_FLAG_READ) == 0)) {
    return MINIRV_EINVAL;
  }

  if ((flags & ELF_FLAG_READ) != 0) {
    result |= VM_PAGE_READ;
  }
  if ((flags & ELF_FLAG_WRITE) != 0) {
    result |= VM_PAGE_WRITE;
  }
  if ((flags & ELF_FLAG_EXECUTE) != 0) {
    result |= VM_PAGE_EXECUTE;
  }
  if (result == 0) {
    return MINIRV_EINVAL;
  }

  *permissions = result;
  return MINIRV_OK;
}

static i32 clear_mapping(struct address_space *space,
                         vaddr_t start,
                         usize length)
{
  usize cleared = 0;

  while (cleared < length) {
    paddr_t physical_address;
    u64 permissions;
    u64 *words;
    usize index;

    if (address_space_query(
            space,
            start + cleared,
            &physical_address,
            &permissions) != MINIRV_OK) {
      return MINIRV_EFAULT;
    }

    words = (u64 *)(vaddr_t)physical_address;
    for (index = 0;
         index < MINIRV_PAGE_SIZE / sizeof(u64);
         ++index) {
      words[index] = 0;
    }
    cleared += MINIRV_PAGE_SIZE;
  }

  return MINIRV_OK;
}

static i32 read_segment(struct vfs_file *file,
                        struct address_space *space,
                        const struct elf64_program_header *header)
{
  u64 copied = 0;

  while (copied < header->file_size) {
    vaddr_t virtual_address =
        header->virtual_address + copied;
    usize page_remaining =
        MINIRV_PAGE_SIZE -
        (virtual_address & (MINIRV_PAGE_SIZE - 1ULL));
    u64 remaining = header->file_size - copied;
    usize chunk = remaining < page_remaining
                      ? (usize)remaining
                      : page_remaining;
    paddr_t physical_address;
    u64 permissions;
    i32 result;

    if (address_space_query(
            space,
            virtual_address,
            &physical_address,
            &permissions) != MINIRV_OK) {
      return MINIRV_EFAULT;
    }

    result = read_exact(
        file,
        (void *)(vaddr_t)physical_address,
        chunk,
        header->offset + copied);
    if (result != MINIRV_OK) {
      return result;
    }
    copied += chunk;
  }

  return MINIRV_OK;
}

static i32 load_segment(
    struct vfs_file *file,
    struct address_space *space,
    const struct elf64_program_header *header)
{
  u64 segment_end;
  u64 file_end;
  u64 mapping_end;
  vaddr_t mapping_start;
  usize mapping_length;
  u64 permissions;
  i32 result;

  if (header->memory_size == 0) {
    return header->file_size == 0
               ? MINIRV_OK
               : MINIRV_EINVAL;
  }

  if (header->file_size > header->memory_size ||
      header->virtual_address < MINIRV_PAGE_SIZE ||
      add_overflow(
          header->virtual_address,
          header->memory_size,
          &segment_end) != 0 ||
      segment_end > EXEC_GUARD_BASE ||
      add_overflow(
          header->offset,
          header->file_size,
          &file_end) != 0 ||
      (header->alignment > 1 &&
       ((header->alignment &
         (header->alignment - 1ULL)) != 0 ||
        ((header->virtual_address - header->offset) &
         (header->alignment - 1ULL)) != 0))) {
    return MINIRV_EINVAL;
  }

  result = segment_permissions(
      header->flags, &permissions);
  if (result != MINIRV_OK) {
    return result;
  }

  mapping_start = align_down(
      header->virtual_address, MINIRV_PAGE_SIZE);
  if (align_up(
          segment_end,
          MINIRV_PAGE_SIZE,
          &mapping_end) == 0 ||
      mapping_end <= mapping_start) {
    return MINIRV_EINVAL;
  }
  mapping_length = (usize)(mapping_end - mapping_start);

  result = address_space_allocate_user(
      space,
      mapping_start,
      mapping_length,
      permissions);
  if (result == MINIRV_EEXIST) {
    return MINIRV_EINVAL;
  }
  if (result != MINIRV_OK) {
    return result;
  }

  result = clear_mapping(
      space, mapping_start, mapping_length);
  if (result != MINIRV_OK) {
    return result;
  }

  return read_segment(file, space, header);
}

static i32 load_elf(struct vfs_file *file,
                    struct address_space **space_result,
                    vaddr_t *entry_result)
{
  struct elf64_header header;
  struct address_space *space;
  u32 loaded_segments = 0;
  u32 index;
  i32 result;

  if (file == (struct vfs_file *)0 ||
      space_result == (struct address_space **)0 ||
      entry_result == (vaddr_t *)0) {
    return MINIRV_EINVAL;
  }
  *space_result = (struct address_space *)0;
  *entry_result = 0;

  result = read_exact(file, &header, sizeof(header), 0);
  if (result != MINIRV_OK) {
    return result;
  }
  result = validate_elf_header(&header);
  if (result != MINIRV_OK) {
    return result;
  }

  space = address_space_create();
  if (space == (struct address_space *)0) {
    return MINIRV_ENOMEM;
  }

  for (index = 0;
       index < header.program_header_count;
       ++index) {
    struct elf64_program_header program_header;
    u64 index_offset;
    u64 file_offset;

    if (multiply_overflow(
            index,
            header.program_header_size,
            &index_offset) != 0 ||
        add_overflow(
            header.program_header_offset,
            index_offset,
            &file_offset) != 0) {
      result = MINIRV_EINVAL;
      goto failure;
    }

    result = read_exact(
        file,
        &program_header,
        sizeof(program_header),
        file_offset);
    if (result != MINIRV_OK) {
      goto failure;
    }
    if (program_header.type != ELF_PROGRAM_LOAD) {
      continue;
    }

    result = load_segment(
        file, space, &program_header);
    if (result != MINIRV_OK) {
      goto failure;
    }
    if (program_header.memory_size != 0) {
      ++loaded_segments;
    }
  }

  if (loaded_segments == 0) {
    result = MINIRV_EINVAL;
    goto failure;
  }

  {
    paddr_t physical_address;
    u64 permissions;

    if (address_space_query(
            space,
            header.entry,
            &physical_address,
            &permissions) != MINIRV_OK ||
        (permissions &
         (VM_PAGE_USER | VM_PAGE_EXECUTE)) !=
            (VM_PAGE_USER | VM_PAGE_EXECUTE)) {
      result = MINIRV_EINVAL;
      goto failure;
    }
  }

  result = address_space_allocate_user(
      space,
      EXEC_STACK_BASE,
      MINIRV_PAGE_SIZE,
      VM_PAGE_READ | VM_PAGE_WRITE);
  if (result != MINIRV_OK) {
    goto failure;
  }
  result = clear_mapping(
      space, EXEC_STACK_BASE, MINIRV_PAGE_SIZE);
  if (result != MINIRV_OK) {
    goto failure;
  }

  *space_result = space;
  *entry_result = header.entry;
  return MINIRV_OK;

failure:
  address_space_destroy(space);
  return result;
}

static i32 read_user_argument_pointer(
    struct address_space *space,
    vaddr_t user_arguments,
    u32 index,
    vaddr_t *value)
{
  u64 offset;
  u64 address;

  if (multiply_overflow(index, sizeof(vaddr_t),
                        &offset) != 0 ||
      add_overflow(user_arguments, offset,
                   &address) != 0) {
    return MINIRV_EFAULT;
  }

  return copy_from_user(
      space, value, address, sizeof(*value));
}

static i32 collect_arguments(
    struct address_space *space,
    vaddr_t user_arguments,
    char *scratch,
    struct exec_arguments *arguments)
{
  usize used = 0;
  u32 index;

  arguments->count = 0;
  if (user_arguments == 0) {
    return MINIRV_OK;
  }

  for (index = 0;
       index < MINIRV_USER_MAX_ARGUMENTS;
       ++index) {
    vaddr_t string_address;
    usize maximum_length =
        MINIRV_USER_MAX_COMMAND_LENGTH;
    usize length;
    i32 result = read_user_argument_pointer(
        space, user_arguments, index, &string_address);

    if (result != MINIRV_OK) {
      return MINIRV_EFAULT;
    }
    if (string_address == 0) {
      arguments->count = index;
      return MINIRV_OK;
    }
    if (used >= MINIRV_PAGE_SIZE) {
      return MINIRV_EINVAL;
    }
    if (maximum_length > MINIRV_PAGE_SIZE - used) {
      maximum_length = MINIRV_PAGE_SIZE - used;
    }

    result = copy_string_from_user(
        space,
        scratch + used,
        string_address,
        maximum_length);
    if (result != MINIRV_OK) {
      return result == MINIRV_EFAULT
                 ? MINIRV_EFAULT
                 : MINIRV_EINVAL;
    }

    for (length = 0;
         length < maximum_length &&
         scratch[used + length] != '\0';
         ++length) {
    }
    if (length >= maximum_length) {
      return MINIRV_EINVAL;
    }
    ++length;
    arguments->offsets[index] = used;
    arguments->lengths[index] = length;
    used += length;
  }

  {
    vaddr_t terminator;
    i32 result = read_user_argument_pointer(
        space,
        user_arguments,
        MINIRV_USER_MAX_ARGUMENTS,
        &terminator);

    if (result != MINIRV_OK) {
      return MINIRV_EFAULT;
    }
    if (terminator != 0) {
      return MINIRV_EINVAL;
    }
  }

  arguments->count = MINIRV_USER_MAX_ARGUMENTS;
  return MINIRV_OK;
}

static i32 copy_kernel_string(
    const char *source,
    char *destination,
    usize maximum_length,
    usize *length_result)
{
  usize length;

  if (source == (const char *)0 ||
      destination == (char *)0 ||
      maximum_length == 0 ||
      length_result == (usize *)0) {
    return MINIRV_EINVAL;
  }

  for (length = 0;
       length < maximum_length;
       ++length) {
    destination[length] = source[length];
    if (source[length] == '\0') {
      *length_result = length + 1U;
      return MINIRV_OK;
    }
  }

  return MINIRV_EINVAL;
}

static i32 collect_kernel_arguments(
    const char *const source[],
    char *scratch,
    struct exec_arguments *arguments)
{
  usize used = 0;
  u32 index;

  if (scratch == (char *)0 ||
      arguments == (struct exec_arguments *)0) {
    return MINIRV_EINVAL;
  }
  arguments->count = 0;
  if (source == (const char *const *)0) {
    return MINIRV_OK;
  }

  for (index = 0;
       index < MINIRV_USER_MAX_ARGUMENTS;
       ++index) {
    usize length;
    usize maximum_length;
    i32 result;

    if (source[index] == (const char *)0) {
      arguments->count = index;
      return MINIRV_OK;
    }
    if (used >= MINIRV_PAGE_SIZE) {
      return MINIRV_EINVAL;
    }

    maximum_length = MINIRV_USER_MAX_COMMAND_LENGTH;
    if (maximum_length > MINIRV_PAGE_SIZE - used) {
      maximum_length = MINIRV_PAGE_SIZE - used;
    }
    result = copy_kernel_string(
        source[index],
        scratch + used,
        maximum_length,
        &length);
    if (result != MINIRV_OK) {
      return result;
    }

    arguments->offsets[index] = used;
    arguments->lengths[index] = length;
    used += length;
  }

  if (source[MINIRV_USER_MAX_ARGUMENTS] !=
      (const char *)0) {
    return MINIRV_EINVAL;
  }

  arguments->count = MINIRV_USER_MAX_ARGUMENTS;
  return MINIRV_OK;
}

static i32 build_user_stack(
    struct address_space *space,
    const char *scratch,
    const struct exec_arguments *arguments,
    vaddr_t *stack_pointer_result,
    vaddr_t *argv_result)
{
  vaddr_t argument_addresses[
      MINIRV_USER_MAX_ARGUMENTS + 1U];
  vaddr_t string_pointer = EXEC_STACK_TOP;
  vaddr_t argv_address;
  usize pointer_bytes;
  u32 index;

  for (index = arguments->count;
       index > 0;
       --index) {
    u32 argument_index = index - 1U;
    usize length = arguments->lengths[argument_index];

    if (length > string_pointer - EXEC_STACK_BASE) {
      return MINIRV_EINVAL;
    }
    string_pointer -= length;
    if (copy_to_user(
            space,
            string_pointer,
            scratch + arguments->offsets[argument_index],
            length) != MINIRV_OK) {
      return MINIRV_EFAULT;
    }
    argument_addresses[argument_index] = string_pointer;
  }
  argument_addresses[arguments->count] = 0;

  pointer_bytes =
      (arguments->count + 1U) * sizeof(vaddr_t);
  if (pointer_bytes > string_pointer - EXEC_STACK_BASE) {
    return MINIRV_EINVAL;
  }
  argv_address = align_down(
      string_pointer - pointer_bytes,
      MINIRV_USER_STACK_ALIGNMENT);
  if (argv_address < EXEC_STACK_BASE ||
      (argv_address &
       (MINIRV_USER_STACK_ALIGNMENT - 1ULL)) != 0) {
    return MINIRV_EINVAL;
  }

  if (copy_to_user(
          space,
          argv_address,
          argument_addresses,
          pointer_bytes) != MINIRV_OK) {
    return MINIRV_EFAULT;
  }

  *stack_pointer_result = argv_address;
  *argv_result = argv_address;
  return MINIRV_OK;
}

void process_user_image_destroy(
    struct process_user_image *image)
{
  if (image == (struct process_user_image *)0) {
    return;
  }

  if (image->space != (struct address_space *)0) {
    address_space_destroy(image->space);
  }
  image->space = (struct address_space *)0;
  image->entry_address = 0;
  image->stack_pointer = 0;
  image->argument_vector = 0;
  image->argument_count = 0;
}

i32 process_user_image_load_kernel(
    const char *path,
    const char *const arguments[],
    struct process_user_image *image)
{
  struct address_space *space =
      (struct address_space *)0;
  struct vfs_file *file = (struct vfs_file *)0;
  struct exec_arguments collected;
  char *scratch;
  usize path_length;
  vaddr_t entry_address;
  vaddr_t stack_pointer;
  vaddr_t argument_vector;
  i32 result;

  if (path == (const char *)0 ||
      image == (struct process_user_image *)0) {
    return MINIRV_EINVAL;
  }
  image->space = (struct address_space *)0;
  image->entry_address = 0;
  image->stack_pointer = 0;
  image->argument_vector = 0;
  image->argument_count = 0;

  scratch = (char *)page_alloc();
  if (scratch == (char *)0) {
    return MINIRV_ENOMEM;
  }

  result = copy_kernel_string(
      path,
      scratch,
      MINIRV_MAX_PATH_LENGTH,
      &path_length);
  if (result != MINIRV_OK ||
      path_length <= 1U ||
      scratch[0] != '/') {
    result = MINIRV_EINVAL;
    goto cleanup;
  }

  result = vfs_open_kernel(scratch, &file);
  if (result != MINIRV_OK) {
    goto cleanup;
  }

  result = collect_kernel_arguments(
      arguments, scratch, &collected);
  if (result != MINIRV_OK) {
    goto cleanup;
  }

  result = load_elf(file, &space, &entry_address);
  if (result != MINIRV_OK) {
    goto cleanup;
  }

  result = build_user_stack(
      space,
      scratch,
      &collected,
      &stack_pointer,
      &argument_vector);
  if (result != MINIRV_OK) {
    goto cleanup;
  }

  vfs_close_kernel(file);
  page_free(scratch);
  image->space = space;
  image->entry_address = entry_address;
  image->stack_pointer = stack_pointer;
  image->argument_vector = argument_vector;
  image->argument_count = collected.count;
  return MINIRV_OK;

cleanup:
  if (file != (struct vfs_file *)0) {
    vfs_close_kernel(file);
  }
  if (space != (struct address_space *)0) {
    address_space_destroy(space);
  }
  page_free(scratch);
  return result;
}

i64 process_exec_syscall(void)
{
  struct process *process;
  struct address_space *old_space;
  struct address_space *new_space =
      (struct address_space *)0;
  struct address_space *replaced_space =
      (struct address_space *)0;
  struct vfs_file *file = (struct vfs_file *)0;
  struct exec_arguments arguments;
  char *scratch;
  vaddr_t user_arguments;
  vaddr_t entry_address;
  vaddr_t stack_pointer;
  vaddr_t argv_address;
  i32 result;

  if (spinlock_held_count() != 0 ||
      interrupt_disable_depth() != 0) {
    exec_fail_stop();
  }

  process = process_current();
  old_space = process_current_address_space();
  if (process == (struct process *)0 ||
      old_space == (struct address_space *)0) {
    exec_fail_stop();
  }

  result = syscall_get_address(1, &user_arguments);
  if (result != MINIRV_OK) {
    return result;
  }

  scratch = (char *)page_alloc();
  if (scratch == (char *)0) {
    return MINIRV_ENOMEM;
  }

  result = syscall_get_string(
      0, scratch, MINIRV_MAX_PATH_LENGTH);
  if (result != MINIRV_OK) {
    goto cleanup;
  }
  if (scratch[0] != '/') {
    result = MINIRV_EINVAL;
    goto cleanup;
  }

  result = vfs_open_kernel(scratch, &file);
  if (result != MINIRV_OK) {
    goto cleanup;
  }

  result = collect_arguments(
      old_space, user_arguments, scratch, &arguments);
  if (result != MINIRV_OK) {
    goto cleanup;
  }

  result = load_elf(file, &new_space, &entry_address);
  if (result != MINIRV_OK) {
    goto cleanup;
  }

  result = build_user_stack(
      new_space,
      scratch,
      &arguments,
      &stack_pointer,
      &argv_address);
  if (result != MINIRV_OK) {
    goto cleanup;
  }

  vfs_close_kernel(file);
  file = (struct vfs_file *)0;
  page_free(scratch);
  scratch = (char *)0;

  result = trap_exec_process(
      process,
      new_space,
      entry_address,
      stack_pointer,
      arguments.count,
      argv_address,
      &replaced_space);
  if (result != MINIRV_OK) {
    goto cleanup;
  }

  new_space = (struct address_space *)0;
  address_space_destroy(replaced_space);
  return arguments.count;

cleanup:
  if (file != (struct vfs_file *)0) {
    vfs_close_kernel(file);
  }
  if (new_space != (struct address_space *)0) {
    address_space_destroy(new_space);
  }
  if (scratch != (char *)0) {
    page_free(scratch);
  }
  return result;
}
