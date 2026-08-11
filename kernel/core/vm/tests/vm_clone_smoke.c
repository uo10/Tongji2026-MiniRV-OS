#include "../vm_internal.h"
#include "../../../include/api/core/memory.h"
#include "../../../include/base/error.h"
#include "../../arch/riscv/csr.h"
#include "../../sync/sync_internal.h"

#ifndef MINIRV_VM_CLONE_TEST_HARTS
#define MINIRV_VM_CLONE_TEST_HARTS 4
#endif

#define VM_CLONE_TEST_ROUNDS 12U
#define VM_CLONE_TEST_MAPPING_COUNT 4U
#define VM_CLONE_TEST_RW_ADDRESS 0x00004000ULL
#define VM_CLONE_TEST_RX_ADDRESS 0x00200000ULL
#define VM_CLONE_TEST_RO_ADDRESS 0x40000000ULL
#define VM_CLONE_TEST_EXTERNAL_ADDRESS 0x80000000ULL
#define VM_CLONE_TEST_HOLE_ADDRESS 0x00600000ULL
#define VM_CLONE_TEST_MMIO_ADDRESS 0x10000000ULL
#define VM_CLONE_TEST_RESERVED_PTE_BIT (1ULL << 63)
#define VM_CLONE_TEST_OOM_FREE_PAGES 5ULL
#define MINIRV_QEMU_TEST_ADDRESS 0x00100000ULL
#define MINIRV_QEMU_TEST_PASS 0x00005555U
#define MINIRV_QEMU_TEST_FAIL_SIGNATURE 0x00003333U

struct vm_clone_test_mapping {
  vaddr_t virtual_address;
  u64 permissions;
  u8 seed;
};

static const struct vm_clone_test_mapping
    vm_clone_test_mappings[VM_CLONE_TEST_MAPPING_COUNT] = {
      {
        VM_CLONE_TEST_RW_ADDRESS,
        VM_PAGE_READ | VM_PAGE_WRITE | VM_PAGE_USER,
        0x11
      },
      {
        VM_CLONE_TEST_RX_ADDRESS,
        VM_PAGE_READ | VM_PAGE_EXECUTE | VM_PAGE_USER,
        0x37
      },
      {
        VM_CLONE_TEST_RO_ADDRESS,
        VM_PAGE_READ | VM_PAGE_USER,
        0x59
      },
      {
        VM_CLONE_TEST_EXTERNAL_ADDRESS,
        VM_PAGE_READ | VM_PAGE_WRITE | VM_PAGE_USER,
        0x7d
      }
    };

static volatile u64 vm_clone_test_ready;
static volatile u64 vm_clone_test_cpus_ready;
static volatile u64 vm_clone_test_start;
static volatile u64 vm_clone_test_finished_harts;
static volatile u64 vm_clone_test_successes;
static volatile u64 vm_clone_test_failures;
static struct address_space *vm_clone_test_source;
static void *vm_clone_test_external_page;
static void *vm_clone_test_trap_frame_page;
static void *vm_clone_test_trampoline_page;
static u64 vm_clone_test_initial_free_pages;

static u64 atomic_add(volatile u64 *address, u64 value)
{
  u64 previous;

  __asm__ volatile(
      "amoadd.d %0, %2, (%1)"
      : "=r"(previous)
      : "r"(address), "r"(value)
      : "memory");

  return previous;
}

static void record_failure(u64 failure_mask)
{
  u64 previous;

  __asm__ volatile(
      "amoor.d %0, %2, (%1)"
      : "=r"(previous)
      : "r"(&vm_clone_test_failures), "r"(failure_mask)
      : "memory");

  (void)previous;
}

static i32 first_failure_code(u64 failures)
{
  i32 code = 1;

  while ((failures & 1ULL) == 0) {
    failures >>= 1;
    ++code;
  }

  return code;
}

__attribute__((noreturn))
static void finish_test(i32 failed)
{
  volatile u32 *test_device =
      (volatile u32 *)(vaddr_t)MINIRV_QEMU_TEST_ADDRESS;
  u32 result = MINIRV_QEMU_TEST_PASS;

  if (failed > 0) {
    result = ((u32)failed << 16) |
             MINIRV_QEMU_TEST_FAIL_SIGNATURE;
  }

  (void)riscv_interrupt_disable();
  vm_cpu_disable();
  riscv_memory_fence();
  *test_device = result;
  riscv_memory_fence();

  for (;;) {
    riscv_wait_for_interrupt();
  }
}

static void wait_for_counter(volatile u64 *counter,
                             u64 expected)
{
  while (*counter != expected) {
    __asm__ volatile("nop");
  }

  riscv_memory_fence();
}

static u8 expected_byte(u8 seed, usize offset)
{
  return (u8)(seed +
              (u8)((offset * 29ULL +
                    (offset >> 3ULL)) & 0xffULL));
}

static void fill_page(void *page, u8 seed)
{
  u8 *bytes = (u8 *)page;
  usize offset;

  for (offset = 0; offset < MINIRV_PAGE_SIZE; ++offset) {
    bytes[offset] = expected_byte(seed, offset);
  }
}

static int fill_source_mapping(
    const struct vm_clone_test_mapping *mapping)
{
  paddr_t physical_address;
  u64 permissions;

  if (address_space_query(
          vm_clone_test_source,
          mapping->virtual_address,
          &physical_address,
          &permissions) != MINIRV_OK ||
      permissions != mapping->permissions) {
    return 0;
  }

  fill_page((void *)(vaddr_t)physical_address,
            mapping->seed);
  return 1;
}

static int prepare_source_address_space(void)
{
  u32 index;

  vm_clone_test_initial_free_pages = memory_free_pages();
  vm_clone_test_source = address_space_create();
  if (vm_clone_test_source == (struct address_space *)0) {
    return 0;
  }

  for (index = 0;
       index < VM_CLONE_TEST_MAPPING_COUNT - 1U;
       ++index) {
    const struct vm_clone_test_mapping *mapping =
        &vm_clone_test_mappings[index];

    if (address_space_allocate_user(
            vm_clone_test_source,
            mapping->virtual_address,
            MINIRV_PAGE_SIZE,
            mapping->permissions) != MINIRV_OK) {
      return 0;
    }
  }

  vm_clone_test_external_page = page_alloc();
  vm_clone_test_trap_frame_page = page_alloc();
  vm_clone_test_trampoline_page = page_alloc();
  if (vm_clone_test_external_page == (void *)0 ||
      vm_clone_test_trap_frame_page == (void *)0 ||
      vm_clone_test_trampoline_page == (void *)0) {
    return 0;
  }

  if (address_space_map_page(
          vm_clone_test_source,
          VM_CLONE_TEST_EXTERNAL_ADDRESS,
          (paddr_t)(vaddr_t)vm_clone_test_external_page,
          vm_clone_test_mappings[
              VM_CLONE_TEST_MAPPING_COUNT - 1U].permissions,
          0) != MINIRV_OK ||
      address_space_map_page(
          vm_clone_test_source,
          VM_TRAP_FRAME_ADDRESS,
          (paddr_t)(vaddr_t)vm_clone_test_trap_frame_page,
          VM_PAGE_READ | VM_PAGE_WRITE,
          0) != MINIRV_OK ||
      address_space_map_page(
          vm_clone_test_source,
          VM_TRAMPOLINE_ADDRESS,
          (paddr_t)(vaddr_t)vm_clone_test_trampoline_page,
          VM_PAGE_READ | VM_PAGE_EXECUTE,
          0) != MINIRV_OK) {
    return 0;
  }

  for (index = 0;
       index < VM_CLONE_TEST_MAPPING_COUNT;
       ++index) {
    if (fill_source_mapping(
            &vm_clone_test_mappings[index]) == 0) {
      return 0;
    }
  }

  riscv_memory_fence();
  return 1;
}

static void validate_cloned_mapping(
    struct address_space *clone,
    const struct vm_clone_test_mapping *mapping)
{
  paddr_t source_physical;
  paddr_t clone_physical;
  u64 source_permissions;
  u64 clone_permissions;
  usize offset;

  if (address_space_query(
          vm_clone_test_source,
          mapping->virtual_address,
          &source_physical,
          &source_permissions) != MINIRV_OK ||
      address_space_query(
          clone,
          mapping->virtual_address,
          &clone_physical,
          &clone_permissions) != MINIRV_OK ||
      source_permissions != mapping->permissions ||
      clone_permissions != mapping->permissions) {
    record_failure(1ULL << 3);
    return;
  }

  if (source_physical == clone_physical) {
    record_failure(1ULL << 4);
  }

  for (offset = 0; offset < MINIRV_PAGE_SIZE; ++offset) {
    u8 expected = expected_byte(mapping->seed, offset);

    if (((const u8 *)(vaddr_t)source_physical)[offset] != expected ||
        ((const u8 *)(vaddr_t)clone_physical)[offset] != expected) {
      record_failure(1ULL << 5);
      break;
    }
  }

  ((u8 *)(vaddr_t)clone_physical)[0] ^= 0xffU;
  riscv_memory_fence();
  if (((const u8 *)(vaddr_t)source_physical)[0] !=
          expected_byte(mapping->seed, 0) ||
      ((const u8 *)(vaddr_t)clone_physical)[0] ==
          ((const u8 *)(vaddr_t)source_physical)[0]) {
    record_failure(1ULL << 6);
  }
}

static void validate_clone(struct address_space *clone)
{
  paddr_t physical_address;
  u64 permissions;
  u32 index;

  if (clone == (struct address_space *)0 ||
      clone == vm_clone_test_source ||
      clone->root == vm_clone_test_source->root ||
      clone->metadata_page ==
          vm_clone_test_source->metadata_page ||
      clone->is_kernel != 0) {
    record_failure(1ULL << 2);
    return;
  }

  for (index = 0;
       index < VM_CLONE_TEST_MAPPING_COUNT;
       ++index) {
    validate_cloned_mapping(
        clone, &vm_clone_test_mappings[index]);
  }

  if (address_space_query(
          clone,
          VM_CLONE_TEST_HOLE_ADDRESS,
          &physical_address,
          &permissions) != MINIRV_ENOENT ||
      address_space_query(
          clone,
          VM_TRAP_FRAME_ADDRESS,
          &physical_address,
          &permissions) != MINIRV_ENOENT ||
      address_space_query(
          clone,
          VM_TRAMPOLINE_ADDRESS,
          &physical_address,
          &permissions) != MINIRV_ENOENT) {
    record_failure(1ULL << 7);
  }
}

static void run_clone_rounds(void)
{
  u32 round;

  for (round = 0; round < VM_CLONE_TEST_ROUNDS; ++round) {
    struct address_space *clone =
        (struct address_space *)0;

    if (address_space_clone_user(
            vm_clone_test_source,
            &clone) != MINIRV_OK ||
        clone == (struct address_space *)0) {
      record_failure(1ULL << 1);
      if (clone != (struct address_space *)0) {
        address_space_destroy(clone);
      }
      continue;
    }

    validate_clone(clone);
    address_space_destroy(clone);
    (void)atomic_add(&vm_clone_test_successes, 1);
  }
}

static void validate_invalid_inputs(void)
{
  struct address_space *result =
      (struct address_space *)(vaddr_t)1;
  i32 clone_result;

  if (address_space_clone_user(
          (const struct address_space *)0,
          &result) != MINIRV_EINVAL ||
      result != (struct address_space *)0 ||
      address_space_clone_user(
          vm_clone_test_source,
          (struct address_space **)0) != MINIRV_EINVAL) {
    record_failure(1ULL << 9);
  }

  result = (struct address_space *)(vaddr_t)1;
  if (address_space_clone_user(
          (const struct address_space *)(vaddr_t)
              VM_CLONE_TEST_MMIO_ADDRESS,
          &result) != MINIRV_EINVAL ||
      result != (struct address_space *)0) {
    record_failure(1ULL << 9);
  }

  result = (struct address_space *)(vaddr_t)1;
  if (address_space_clone_user(
          (const struct address_space *)(
              (vaddr_t)vm_clone_test_source + 1ULL),
          &result) != MINIRV_EINVAL ||
      result != (struct address_space *)0) {
    record_failure(1ULL << 9);
  }

  vm_clone_test_source->is_kernel = 1;
  result = (struct address_space *)(vaddr_t)1;
  clone_result = address_space_clone_user(
      vm_clone_test_source, &result);
  vm_clone_test_source->is_kernel = 0;
  if (clone_result != MINIRV_EINVAL ||
      result != (struct address_space *)0) {
    record_failure(1ULL << 9);
  }

  vm_clone_test_source->metadata_page = (void *)0;
  result = (struct address_space *)(vaddr_t)1;
  clone_result = address_space_clone_user(
      vm_clone_test_source, &result);
  vm_clone_test_source->metadata_page =
      (void *)vm_clone_test_source;
  if (clone_result != MINIRV_EINVAL ||
      result != (struct address_space *)0) {
    record_failure(1ULL << 9);
  }
}

static void validate_mmio_rejection(void)
{
  struct address_space *unsafe_space =
      address_space_create();
  struct address_space *clone =
      (struct address_space *)(vaddr_t)1;
  u64 free_before_clone;

  if (unsafe_space == (struct address_space *)0 ||
      address_space_map_page(
          unsafe_space,
          VM_CLONE_TEST_RW_ADDRESS,
          VM_CLONE_TEST_MMIO_ADDRESS,
          VM_PAGE_READ | VM_PAGE_USER,
          0) != MINIRV_OK) {
    record_failure(1ULL << 10);
    if (unsafe_space != (struct address_space *)0) {
      address_space_destroy(unsafe_space);
    }
    return;
  }

  free_before_clone = memory_free_pages();
  if (address_space_clone_user(
          unsafe_space,
          &clone) != MINIRV_EFAULT ||
      clone != (struct address_space *)0) {
    record_failure(1ULL << 10);
    if (clone != (struct address_space *)0 &&
        clone != (struct address_space *)(vaddr_t)1) {
      address_space_destroy(clone);
    }
  }

  if (memory_free_pages() != free_before_clone) {
    record_failure(1ULL << 11);
  }
  address_space_destroy(unsafe_space);
}

static void validate_reserved_pte_rejection(void)
{
  u64 original_entry = vm_clone_test_source->root[0];
  u64 free_before_clone = memory_free_pages();
  struct address_space *clone =
      (struct address_space *)(vaddr_t)1;
  i32 clone_result;

  vm_clone_test_source->root[0] =
      original_entry | VM_CLONE_TEST_RESERVED_PTE_BIT;
  clone_result = address_space_clone_user(
      vm_clone_test_source, &clone);
  vm_clone_test_source->root[0] = original_entry;

  if (clone_result != MINIRV_EFAULT ||
      clone != (struct address_space *)0) {
    record_failure(1ULL << 18);
    if (clone != (struct address_space *)0 &&
        clone != (struct address_space *)(vaddr_t)1) {
      address_space_destroy(clone);
    }
  }

  if (memory_free_pages() != free_before_clone) {
    record_failure(1ULL << 18);
  }
}

static void validate_out_of_memory_rollback(void)
{
  void *held_pages = (void *)0;
  u64 free_before_holding = memory_free_pages();
  struct address_space *clone =
      (struct address_space *)(vaddr_t)1;

  if (free_before_holding <=
      VM_CLONE_TEST_OOM_FREE_PAGES + 8ULL) {
    record_failure(1ULL << 12);
    return;
  }

  while (memory_free_pages() >
         VM_CLONE_TEST_OOM_FREE_PAGES) {
    void *page = page_alloc();

    if (page == (void *)0) {
      record_failure(1ULL << 12);
      break;
    }
    *(void **)page = held_pages;
    held_pages = page;
  }

  if (memory_free_pages() !=
      VM_CLONE_TEST_OOM_FREE_PAGES ||
      address_space_clone_user(
          vm_clone_test_source,
          &clone) != MINIRV_ENOMEM ||
      clone != (struct address_space *)0) {
    record_failure(1ULL << 13);
    if (clone != (struct address_space *)0 &&
        clone != (struct address_space *)(vaddr_t)1) {
      address_space_destroy(clone);
    }
  }

  if (memory_free_pages() !=
      VM_CLONE_TEST_OOM_FREE_PAGES) {
    record_failure(1ULL << 14);
  }

  while (held_pages != (void *)0) {
    void *page = held_pages;

    held_pages = *(void **)page;
    page_free(page);
  }

  if (memory_free_pages() != free_before_holding) {
    record_failure(1ULL << 14);
  }
}

static void cleanup_source_address_space(void)
{
  address_space_destroy(vm_clone_test_source);
  page_free(vm_clone_test_external_page);
  page_free(vm_clone_test_trap_frame_page);
  page_free(vm_clone_test_trampoline_page);
  vm_clone_test_source = (struct address_space *)0;
  vm_clone_test_external_page = (void *)0;
  vm_clone_test_trap_frame_page = (void *)0;
  vm_clone_test_trampoline_page = (void *)0;

  if (memory_free_pages() !=
      vm_clone_test_initial_free_pages) {
    record_failure(1ULL << 15);
  }
}

__attribute__((noreturn))
void kernel_main(u64 hart_id, paddr_t device_tree_address)
{
  if (hart_id >= MINIRV_VM_CLONE_TEST_HARTS ||
      device_tree_address == 0) {
    finish_test(1);
  }

  sync_cpu_init();

  if (hart_id == 0) {
    memory_system_init();
    vm_system_init();
    if (prepare_source_address_space() == 0) {
      finish_test(1);
    }
    riscv_memory_fence();
    vm_clone_test_ready = 1;
  } else {
    wait_for_counter(&vm_clone_test_ready, 1);
  }

  vm_cpu_init();
  if ((riscv_read_satp() >> 60ULL) != VM_SV39_MODE) {
    record_failure(1ULL << 16);
  }

  (void)atomic_add(&vm_clone_test_cpus_ready, 1);
  if (hart_id == 0) {
    wait_for_counter(&vm_clone_test_cpus_ready,
                     MINIRV_VM_CLONE_TEST_HARTS);
    vm_clone_test_start = 1;
    riscv_memory_fence();
  } else {
    wait_for_counter(&vm_clone_test_start, 1);
  }

  run_clone_rounds();
  (void)atomic_add(&vm_clone_test_finished_harts, 1);

  if (hart_id == 0) {
    wait_for_counter(&vm_clone_test_finished_harts,
                     MINIRV_VM_CLONE_TEST_HARTS);

    if (vm_clone_test_successes !=
        (u64)MINIRV_VM_CLONE_TEST_HARTS *
            VM_CLONE_TEST_ROUNDS) {
      record_failure(1ULL << 8);
    }

    validate_invalid_inputs();
    validate_mmio_rejection();
    validate_reserved_pte_rejection();
    validate_out_of_memory_rollback();
    cleanup_source_address_space();

#ifdef MINIRV_VM_CLONE_TEST_FORCE_FAILURE
    record_failure(1ULL << 17);
#endif

    finish_test(
        vm_clone_test_failures == 0
            ? 0
            : first_failure_code(
                  vm_clone_test_failures));
  }

  for (;;) {
    riscv_wait_for_interrupt();
  }
}
