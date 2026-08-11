#ifndef MINIRV_CORE_VM_INTERNAL_H
#define MINIRV_CORE_VM_INTERNAL_H

#include "../../include/base/types.h"
#include "../../include/base/constants.h"

#define VM_PAGE_READ (1ULL << 0)
#define VM_PAGE_WRITE (1ULL << 1)
#define VM_PAGE_EXECUTE (1ULL << 2)
#define VM_PAGE_USER (1ULL << 3)

#define VM_SV39_MODE 8ULL
#define VM_SV39_MAX_USER_ADDRESS (1ULL << 38)
#define VM_TRAMPOLINE_ADDRESS \
  (VM_SV39_MAX_USER_ADDRESS - MINIRV_PAGE_SIZE)
#define VM_TRAP_FRAME_ADDRESS \
  (VM_TRAMPOLINE_ADDRESS - MINIRV_PAGE_SIZE)
#define VM_USER_ADDRESS_LIMIT VM_TRAP_FRAME_ADDRESS

typedef u64 page_table_entry_t;

struct address_space {
  page_table_entry_t *root;
  void *metadata_page;
  u32 is_kernel;
};

void vm_system_init(void);
void vm_cpu_init(void);
void vm_cpu_disable(void);
u64 vm_kernel_satp(void);
u64 address_space_satp(const struct address_space *space);

i32 vm_kernel_query(vaddr_t virtual_address,
                    paddr_t *physical_address,
                    u64 *permissions);

i32 address_space_map_page(struct address_space *space,
                           vaddr_t virtual_address,
                           paddr_t physical_address,
                           u64 permissions,
                           i32 take_ownership);

i32 address_space_unmap_page(struct address_space *space,
                             vaddr_t virtual_address);

i32 address_space_allocate_user(struct address_space *space,
                                vaddr_t virtual_address,
                                usize length,
                                u64 permissions);

i32 address_space_clone_user(
    const struct address_space *source,
    struct address_space **result);

i32 address_space_query(struct address_space *space,
                        vaddr_t virtual_address,
                        paddr_t *physical_address,
                        u64 *permissions);

#endif
