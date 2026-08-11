#include "vm_internal.h"
#include "../../../boot/include/linker_symbols.h"
#include "../../include/api/core/memory.h"
#include "../../include/api/core/usercopy.h"
#include "../../include/base/constants.h"
#include "../../include/base/error.h"
#include "../arch/riscv/csr.h"
#include "../memory/memory_internal.h"

#define VM_PUBLIC __attribute__((section(".text.vm.public")))

#define SV39_PAGE_SHIFT 12ULL
#define SV39_LEVEL_BITS 9ULL
#define SV39_ENTRIES_PER_TABLE 512ULL

#define PTE_VALID (1ULL << 0)
#define PTE_READ (1ULL << 1)
#define PTE_WRITE (1ULL << 2)
#define PTE_EXECUTE (1ULL << 3)
#define PTE_USER (1ULL << 4)
#define PTE_ACCESSED (1ULL << 6)
#define PTE_DIRTY (1ULL << 7)
#define PTE_OWNED (1ULL << 8)
#define PTE_LEAF_MASK (PTE_READ | PTE_WRITE | PTE_EXECUTE)
#define PTE_FLAGS_MASK ((1ULL << 10) - 1ULL)
#define PTE_PPN_MASK (((1ULL << 44) - 1ULL) << 10)
#define PTE_ALLOWED_MASK (PTE_FLAGS_MASK | PTE_PPN_MASK)
#define PTE_SUPPORTED_LEAF_FLAGS \
  (PTE_VALID | PTE_READ | PTE_WRITE | PTE_EXECUTE | \
   PTE_USER | PTE_ACCESSED | PTE_DIRTY | PTE_OWNED)

#define SATP_MODE_SHIFT 60ULL

#define QEMU_CLINT_START 0x02000000ULL
#define QEMU_CLINT_SIZE 0x00010000ULL
#define QEMU_PLIC_START 0x0c000000ULL
#define QEMU_PLIC_SIZE 0x04000000ULL
#define QEMU_UART_START 0x10000000ULL
#define QEMU_VIRTIO_START 0x10001000ULL

static struct address_space kernel_address_space;
static volatile u32 vm_initialized;

static vaddr_t align_down_page(vaddr_t address)
{
  return address & ~(MINIRV_PAGE_SIZE - 1ULL);
}

static vaddr_t align_up_page(vaddr_t address)
{
  return (address + MINIRV_PAGE_SIZE - 1ULL) &
         ~(MINIRV_PAGE_SIZE - 1ULL);
}

static int address_range_valid(vaddr_t start, usize length)
{
  if (start >= VM_USER_ADDRESS_LIMIT) {
    return 0;
  }

  return length <= VM_USER_ADDRESS_LIMIT - start;
}

static u64 pte_from_physical(paddr_t physical_address)
{
  return (physical_address >> SV39_PAGE_SHIFT) << 10ULL;
}

static paddr_t physical_from_pte(u64 entry)
{
  return (entry >> 10ULL) << SV39_PAGE_SHIFT;
}

static int pte_is_leaf(u64 entry)
{
  return (entry & PTE_LEAF_MASK) != 0;
}

static u64 pte_permissions_from_vm(u64 permissions)
{
  u64 pte_permissions = 0;

  if ((permissions & VM_PAGE_READ) != 0) {
    pte_permissions |= PTE_READ;
  }
  if ((permissions & VM_PAGE_WRITE) != 0) {
    pte_permissions |= PTE_WRITE;
  }
  if ((permissions & VM_PAGE_EXECUTE) != 0) {
    pte_permissions |= PTE_EXECUTE;
  }
  if ((permissions & VM_PAGE_USER) != 0) {
    pte_permissions |= PTE_USER;
  }

  return pte_permissions;
}

static u64 vm_permissions_from_pte(u64 entry)
{
  u64 permissions = 0;

  if ((entry & PTE_READ) != 0) {
    permissions |= VM_PAGE_READ;
  }
  if ((entry & PTE_WRITE) != 0) {
    permissions |= VM_PAGE_WRITE;
  }
  if ((entry & PTE_EXECUTE) != 0) {
    permissions |= VM_PAGE_EXECUTE;
  }
  if ((entry & PTE_USER) != 0) {
    permissions |= VM_PAGE_USER;
  }

  return permissions;
}

static int physical_page_is_ram(paddr_t physical_address)
{
  return physical_address >= MINIRV_MEMORY_PHYSICAL_START &&
         physical_address <=
             MINIRV_MEMORY_PHYSICAL_END - MINIRV_PAGE_SIZE;
}

static void copy_page(void *destination,
                      const void *source)
{
  u64 *destination_words = (u64 *)destination;
  const u64 *source_words = (const u64 *)source;
  usize index;

  for (index = 0;
       index < MINIRV_PAGE_SIZE / sizeof(u64);
       ++index) {
    destination_words[index] = source_words[index];
  }
}

__attribute__((noreturn))
static void vm_fail_stop(void)
{
  __asm__ volatile("ebreak");

  for (;;) {
    riscv_wait_for_interrupt();
  }
}

static page_table_entry_t *page_table_walk(page_table_entry_t *root,
                                           vaddr_t virtual_address,
                                           i32 create)
{
  page_table_entry_t *table = root;
  i32 level;

  if (root == (page_table_entry_t *)0 ||
      virtual_address >= VM_SV39_MAX_USER_ADDRESS) {
    return (page_table_entry_t *)0;
  }

  for (level = 2; level > 0; --level) {
    u64 shift = SV39_PAGE_SHIFT + (u64)level * SV39_LEVEL_BITS;
    u64 index =
        (virtual_address >> shift) & (SV39_ENTRIES_PER_TABLE - 1ULL);
    page_table_entry_t *entry = &table[index];

    if ((*entry & PTE_VALID) != 0) {
      if (pte_is_leaf(*entry)) {
        return (page_table_entry_t *)0;
      }

      table = (page_table_entry_t *)(vaddr_t)physical_from_pte(*entry);
      continue;
    }

    if (create == 0) {
      return (page_table_entry_t *)0;
    }

    table = (page_table_entry_t *)page_alloc();
    if (table == (page_table_entry_t *)0) {
      return (page_table_entry_t *)0;
    }

    *entry = pte_from_physical((paddr_t)(vaddr_t)table) | PTE_VALID;
  }

  return &table[
      (virtual_address >> SV39_PAGE_SHIFT) &
      (SV39_ENTRIES_PER_TABLE - 1ULL)];
}

i32 address_space_map_page(struct address_space *space,
                           vaddr_t virtual_address,
                           paddr_t physical_address,
                           u64 permissions,
                           i32 take_ownership)
{
  page_table_entry_t *entry;
  u64 pte_permissions;

  if (space == (struct address_space *)0 ||
      space->root == (page_table_entry_t *)0 ||
      (virtual_address & (MINIRV_PAGE_SIZE - 1ULL)) != 0 ||
      (physical_address & (MINIRV_PAGE_SIZE - 1ULL)) != 0 ||
      virtual_address >= VM_SV39_MAX_USER_ADDRESS) {
    return MINIRV_EINVAL;
  }

  if ((permissions & VM_PAGE_WRITE) != 0 &&
      (permissions & VM_PAGE_READ) == 0) {
    return MINIRV_EINVAL;
  }

  if ((permissions &
       ~(VM_PAGE_READ | VM_PAGE_WRITE | VM_PAGE_EXECUTE | VM_PAGE_USER)) !=
      0) {
    return MINIRV_EINVAL;
  }

  if ((permissions & VM_PAGE_USER) != 0 &&
      virtual_address >= VM_USER_ADDRESS_LIMIT) {
    return MINIRV_EINVAL;
  }

  pte_permissions = pte_permissions_from_vm(permissions);
  if ((pte_permissions & PTE_LEAF_MASK) == 0) {
    return MINIRV_EINVAL;
  }

  entry = page_table_walk(space->root, virtual_address, 1);
  if (entry == (page_table_entry_t *)0) {
    return MINIRV_ENOMEM;
  }

  if ((*entry & PTE_VALID) != 0) {
    return MINIRV_EEXIST;
  }

  *entry = pte_from_physical(physical_address) |
           pte_permissions |
           PTE_VALID |
           PTE_ACCESSED;

  if ((pte_permissions & PTE_WRITE) != 0) {
    *entry |= PTE_DIRTY;
  }

  if (take_ownership != 0) {
    *entry |= PTE_OWNED;
  }

  return MINIRV_OK;
}

i32 address_space_unmap_page(struct address_space *space,
                             vaddr_t virtual_address)
{
  page_table_entry_t *entry;

  if (space == (struct address_space *)0 ||
      space->root == (page_table_entry_t *)0 ||
      (virtual_address & (MINIRV_PAGE_SIZE - 1ULL)) != 0) {
    return MINIRV_EINVAL;
  }

  entry = page_table_walk(space->root, virtual_address, 0);

  if (entry == (page_table_entry_t *)0 ||
      (*entry & PTE_VALID) == 0 ||
      pte_is_leaf(*entry) == 0) {
    return MINIRV_ENOENT;
  }

  if ((*entry & PTE_OWNED) != 0) {
    page_free((void *)(vaddr_t)physical_from_pte(*entry));
  }

  *entry = 0;
  return MINIRV_OK;
}

i32 address_space_allocate_user(struct address_space *space,
                                vaddr_t virtual_address,
                                usize length,
                                u64 permissions)
{
  usize mapped = 0;

  if (space == (struct address_space *)0 ||
      space->is_kernel != 0 ||
      (virtual_address & (MINIRV_PAGE_SIZE - 1ULL)) != 0 ||
      (length & (MINIRV_PAGE_SIZE - 1ULL)) != 0 ||
      address_range_valid(virtual_address, length) == 0) {
    return MINIRV_EINVAL;
  }

  while (mapped < length) {
    void *page = page_alloc();
    i32 result;

    if (page == (void *)0) {
      result = MINIRV_ENOMEM;
    } else {
      result = address_space_map_page(
          space,
          virtual_address + mapped,
          (paddr_t)(vaddr_t)page,
          permissions | VM_PAGE_USER,
          1);
    }

    if (result != MINIRV_OK) {
      usize rollback = 0;

      if (page != (void *)0) {
        page_free(page);
      }

      while (rollback < mapped) {
        (void)address_space_unmap_page(
            space, virtual_address + rollback);
        rollback += MINIRV_PAGE_SIZE;
      }

      return result;
    }

    mapped += MINIRV_PAGE_SIZE;
  }

  return MINIRV_OK;
}

static i32 clone_user_page_table(
    const page_table_entry_t *source_table,
    i32 level,
    vaddr_t virtual_prefix,
    struct address_space *destination)
{
  u64 index;

  if (source_table == (const page_table_entry_t *)0 ||
      destination == (struct address_space *)0 ||
      level < 0 || level > 2) {
    return MINIRV_EFAULT;
  }

  for (index = 0;
       index < SV39_ENTRIES_PER_TABLE;
       ++index) {
    u64 entry = source_table[index];
    u64 shift =
        SV39_PAGE_SHIFT + (u64)level * SV39_LEVEL_BITS;
    vaddr_t virtual_address =
        virtual_prefix | (index << shift);
    paddr_t physical_address;

    if ((entry & PTE_VALID) == 0) {
      continue;
    }

    if ((entry & ~PTE_ALLOWED_MASK) != 0) {
      return MINIRV_EFAULT;
    }

    if (virtual_address >= VM_SV39_MAX_USER_ADDRESS) {
      return MINIRV_EFAULT;
    }

    physical_address = physical_from_pte(entry);
    if (physical_page_is_ram(physical_address) == 0) {
      return MINIRV_EFAULT;
    }

    if (pte_is_leaf(entry) == 0) {
      const page_table_entry_t *child;
      i32 clone_result;

      if (level == 0 ||
          (entry & PTE_FLAGS_MASK) != PTE_VALID) {
        return MINIRV_EFAULT;
      }

      child = (const page_table_entry_t *)(vaddr_t)
          physical_address;
      clone_result = clone_user_page_table(
          child,
          level - 1,
          virtual_address,
          destination);
      if (clone_result != MINIRV_OK) {
        return clone_result;
      }
      continue;
    }

    if (level != 0 ||
        (entry & PTE_FLAGS_MASK &
         ~PTE_SUPPORTED_LEAF_FLAGS) != 0 ||
        ((entry & PTE_WRITE) != 0 &&
         (entry & PTE_READ) == 0)) {
      return MINIRV_EFAULT;
    }

    if ((entry & PTE_USER) != 0) {
      void *destination_page;
      i32 map_result;

      if (virtual_address >= VM_USER_ADDRESS_LIMIT) {
        return MINIRV_EFAULT;
      }

      destination_page = page_alloc();
      if (destination_page == (void *)0) {
        return MINIRV_ENOMEM;
      }

      copy_page(
          destination_page,
          (const void *)(vaddr_t)physical_address);
      map_result = address_space_map_page(
          destination,
          virtual_address,
          (paddr_t)(vaddr_t)destination_page,
          vm_permissions_from_pte(entry),
          1);
      if (map_result != MINIRV_OK) {
        page_free(destination_page);
        return map_result;
      }
    }
  }

  return MINIRV_OK;
}

i32 address_space_clone_user(
    const struct address_space *source,
    struct address_space **result)
{
  struct address_space *destination;
  i32 clone_result;

  if (result == (struct address_space **)0) {
    return MINIRV_EINVAL;
  }
  *result = (struct address_space *)0;

  if (vm_initialized == 0 ||
      source == (const struct address_space *)0 ||
      ((vaddr_t)source &
       (MINIRV_PAGE_SIZE - 1ULL)) != 0 ||
      physical_page_is_ram(
          (paddr_t)(vaddr_t)source) == 0) {
    return MINIRV_EINVAL;
  }

  if (source->metadata_page != (const void *)source ||
      source->root == (page_table_entry_t *)0 ||
      ((vaddr_t)source->root &
       (MINIRV_PAGE_SIZE - 1ULL)) != 0 ||
      physical_page_is_ram(
          (paddr_t)(vaddr_t)source->root) == 0 ||
      source->is_kernel != 0) {
    return MINIRV_EINVAL;
  }

  destination = address_space_create();
  if (destination == (struct address_space *)0) {
    return MINIRV_ENOMEM;
  }

  clone_result = clone_user_page_table(
      source->root, 2, 0, destination);
  if (clone_result != MINIRV_OK) {
    address_space_destroy(destination);
    return clone_result;
  }

  riscv_memory_fence();
  *result = destination;
  return MINIRV_OK;
}

i32 address_space_query(struct address_space *space,
                        vaddr_t virtual_address,
                        paddr_t *physical_address,
                        u64 *permissions)
{
  page_table_entry_t *entry;

  if (space == (struct address_space *)0 ||
      physical_address == (paddr_t *)0 ||
      permissions == (u64 *)0) {
    return MINIRV_EINVAL;
  }

  entry = page_table_walk(space->root, virtual_address, 0);
  if (entry == (page_table_entry_t *)0 ||
      (*entry & PTE_VALID) == 0 ||
      pte_is_leaf(*entry) == 0) {
    return MINIRV_ENOENT;
  }

  *physical_address =
      physical_from_pte(*entry) |
      (virtual_address & (MINIRV_PAGE_SIZE - 1ULL));
  *permissions = vm_permissions_from_pte(*entry);
  return MINIRV_OK;
}

static void destroy_page_table(page_table_entry_t *table, i32 level)
{
  u64 index;

  for (index = 0; index < SV39_ENTRIES_PER_TABLE; ++index) {
    u64 entry = table[index];

    if ((entry & PTE_VALID) == 0) {
      continue;
    }

    if (pte_is_leaf(entry)) {
      if ((entry & PTE_OWNED) != 0) {
        page_free((void *)(vaddr_t)physical_from_pte(entry));
      }
      table[index] = 0;
      continue;
    }

    if (level <= 0) {
      vm_fail_stop();
    }

    {
      page_table_entry_t *child =
          (page_table_entry_t *)(vaddr_t)physical_from_pte(entry);
      destroy_page_table(child, level - 1);
      page_free(child);
      table[index] = 0;
    }
  }
}

VM_PUBLIC
struct address_space *address_space_create(void)
{
  void *metadata_page = page_alloc();
  struct address_space *space;

  if (metadata_page == (void *)0) {
    return (struct address_space *)0;
  }

  space = (struct address_space *)metadata_page;
  space->root = (page_table_entry_t *)page_alloc();
  if (space->root == (page_table_entry_t *)0) {
    page_free(metadata_page);
    return (struct address_space *)0;
  }

  space->metadata_page = metadata_page;
  space->is_kernel = 0;
  return space;
}

VM_PUBLIC
void address_space_destroy(struct address_space *space)
{
  void *metadata_page;

  if (space == (struct address_space *)0) {
    return;
  }

  if (space->is_kernel != 0 ||
      space->root == (page_table_entry_t *)0 ||
      space->metadata_page == (void *)0) {
    vm_fail_stop();
  }

  metadata_page = space->metadata_page;
  destroy_page_table(space->root, 2);
  page_free(space->root);
  page_free(metadata_page);
}

static i32 translate_user_address(struct address_space *space,
                                  vaddr_t virtual_address,
                                  u64 required_permissions,
                                  paddr_t *physical_address)
{
  u64 permissions;
  i32 result = address_space_query(
      space, virtual_address, physical_address, &permissions);

  if (result != MINIRV_OK ||
      (permissions & VM_PAGE_USER) == 0 ||
      (permissions & required_permissions) != required_permissions) {
    return MINIRV_EFAULT;
  }

  return MINIRV_OK;
}

VM_PUBLIC
i32 copy_from_user(struct address_space *space,
                   void *kernel_destination,
                   vaddr_t user_source,
                   usize length)
{
  u8 *destination = (u8 *)kernel_destination;
  usize copied = 0;

  if (space == (struct address_space *)0) {
    return MINIRV_EINVAL;
  }

  if (length == 0) {
    return MINIRV_OK;
  }

  if (kernel_destination == (void *)0 ||
      address_range_valid(user_source, length) == 0) {
    return MINIRV_EFAULT;
  }

  while (copied < length) {
    paddr_t physical_address;
    usize page_remaining =
        MINIRV_PAGE_SIZE -
        ((user_source + copied) & (MINIRV_PAGE_SIZE - 1ULL));
    usize chunk = length - copied;
    usize index;

    if (chunk > page_remaining) {
      chunk = page_remaining;
    }

    if (translate_user_address(
            space,
            user_source + copied,
            VM_PAGE_READ,
            &physical_address) != MINIRV_OK) {
      return MINIRV_EFAULT;
    }

    for (index = 0; index < chunk; ++index) {
      destination[copied + index] =
          ((const u8 *)(vaddr_t)physical_address)[index];
    }

    copied += chunk;
  }

  return MINIRV_OK;
}

VM_PUBLIC
i32 copy_to_user(struct address_space *space,
                 vaddr_t user_destination,
                 const void *kernel_source,
                 usize length)
{
  const u8 *source = (const u8 *)kernel_source;
  usize copied = 0;

  if (space == (struct address_space *)0) {
    return MINIRV_EINVAL;
  }

  if (length == 0) {
    return MINIRV_OK;
  }

  if (kernel_source == (const void *)0 ||
      address_range_valid(user_destination, length) == 0) {
    return MINIRV_EFAULT;
  }

  while (copied < length) {
    paddr_t physical_address;
    usize page_remaining =
        MINIRV_PAGE_SIZE -
        ((user_destination + copied) & (MINIRV_PAGE_SIZE - 1ULL));
    usize chunk = length - copied;
    usize index;

    if (chunk > page_remaining) {
      chunk = page_remaining;
    }

    if (translate_user_address(
            space,
            user_destination + copied,
            VM_PAGE_WRITE,
            &physical_address) != MINIRV_OK) {
      return MINIRV_EFAULT;
    }

    for (index = 0; index < chunk; ++index) {
      ((u8 *)(vaddr_t)physical_address)[index] =
          source[copied + index];
    }

    copied += chunk;
  }

  return MINIRV_OK;
}

VM_PUBLIC
i32 copy_string_from_user(struct address_space *space,
                          char *kernel_destination,
                          vaddr_t user_source,
                          usize maximum_length)
{
  usize copied;

  if (space == (struct address_space *)0 ||
      kernel_destination == (char *)0 ||
      maximum_length == 0) {
    return MINIRV_EINVAL;
  }

  if (address_range_valid(user_source, maximum_length) == 0) {
    return MINIRV_EFAULT;
  }

  for (copied = 0; copied < maximum_length; ++copied) {
    paddr_t physical_address;
    char character;

    if (translate_user_address(
            space,
            user_source + copied,
            VM_PAGE_READ,
            &physical_address) != MINIRV_OK) {
      return MINIRV_EFAULT;
    }

    character = *(const char *)(vaddr_t)physical_address;
    kernel_destination[copied] = character;

    if (character == '\0') {
      return MINIRV_OK;
    }
  }

  return MINIRV_EINVAL;
}

static i32 map_kernel_range(vaddr_t start,
                            vaddr_t end,
                            u64 permissions)
{
  vaddr_t address = align_down_page(start);
  vaddr_t aligned_end = align_up_page(end);

  while (address < aligned_end) {
    i32 result = address_space_map_page(
        &kernel_address_space,
        address,
        (paddr_t)address,
        permissions,
        0);

    if (result != MINIRV_OK) {
      return result;
    }

    address += MINIRV_PAGE_SIZE;
  }

  return MINIRV_OK;
}

static void require_kernel_mapping(vaddr_t start,
                                   vaddr_t end,
                                   u64 permissions)
{
  if (map_kernel_range(start, end, permissions) != MINIRV_OK) {
    vm_fail_stop();
  }
}

void vm_system_init(void)
{
  if (vm_initialized != 0) {
    vm_fail_stop();
  }

  kernel_address_space.root =
      (page_table_entry_t *)page_alloc();
  if (kernel_address_space.root == (page_table_entry_t *)0) {
    vm_fail_stop();
  }

  kernel_address_space.metadata_page = (void *)0;
  kernel_address_space.is_kernel = 1;

  require_kernel_mapping(
      (vaddr_t)__text_start,
      (vaddr_t)__text_end,
      VM_PAGE_READ | VM_PAGE_EXECUTE);
  require_kernel_mapping(
      (vaddr_t)__rodata_start,
      (vaddr_t)__rodata_end,
      VM_PAGE_READ);
  require_kernel_mapping(
      (vaddr_t)__data_start,
      MINIRV_MEMORY_PHYSICAL_END,
      VM_PAGE_READ | VM_PAGE_WRITE);

  if (address_space_map_page(
          &kernel_address_space,
          VM_TRAMPOLINE_ADDRESS,
          (paddr_t)(vaddr_t)__trampoline_start,
          VM_PAGE_READ | VM_PAGE_EXECUTE,
          0) != MINIRV_OK) {
    vm_fail_stop();
  }

  require_kernel_mapping(
      QEMU_CLINT_START,
      QEMU_CLINT_START + QEMU_CLINT_SIZE,
      VM_PAGE_READ | VM_PAGE_WRITE);
  require_kernel_mapping(
      QEMU_PLIC_START,
      QEMU_PLIC_START + QEMU_PLIC_SIZE,
      VM_PAGE_READ | VM_PAGE_WRITE);
  require_kernel_mapping(
      QEMU_UART_START,
      QEMU_UART_START + MINIRV_PAGE_SIZE,
      VM_PAGE_READ | VM_PAGE_WRITE);
  require_kernel_mapping(
      QEMU_VIRTIO_START,
      QEMU_VIRTIO_START + MINIRV_PAGE_SIZE,
      VM_PAGE_READ | VM_PAGE_WRITE);

  riscv_memory_fence();
  vm_initialized = 1;
}

void vm_cpu_init(void)
{
  riscv_write_satp(vm_kernel_satp());
  riscv_flush_tlb_all();
}

void vm_cpu_disable(void)
{
  riscv_write_satp(0);
  riscv_flush_tlb_all();
}

u64 address_space_satp(const struct address_space *space)
{
  u64 root_physical;

  if (space == (const struct address_space *)0 ||
      space->root == (page_table_entry_t *)0 ||
      ((vaddr_t)space->root &
       (MINIRV_PAGE_SIZE - 1ULL)) != 0) {
    vm_fail_stop();
  }

  root_physical =
      (u64)(paddr_t)(vaddr_t)space->root;
  return (VM_SV39_MODE << SATP_MODE_SHIFT) |
         (root_physical >> SV39_PAGE_SHIFT);
}

u64 vm_kernel_satp(void)
{
  if (vm_initialized == 0 ||
      kernel_address_space.root ==
          (page_table_entry_t *)0) {
    vm_fail_stop();
  }

  return address_space_satp(&kernel_address_space);
}

i32 vm_kernel_query(vaddr_t virtual_address,
                    paddr_t *physical_address,
                    u64 *permissions)
{
  if (vm_initialized == 0) {
    return MINIRV_EINVAL;
  }

  return address_space_query(
      &kernel_address_space,
      virtual_address,
      physical_address,
      permissions);
}
