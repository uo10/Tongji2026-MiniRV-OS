#include "../vm_internal.h"
#include "../../../../boot/include/linker_symbols.h"
#include "../../../include/api/core/memory.h"
#include "../../../include/api/core/usercopy.h"
#include "../../../include/base/constants.h"
#include "../../../include/base/error.h"
#include "../../arch/riscv/csr.h"
#include "../../memory/memory_internal.h"
#include "../../sync/sync_internal.h"

#ifndef MINIRV_VM_TEST_HARTS
#define MINIRV_VM_TEST_HARTS 4
#endif

#define VM_TEST_USER_BASE 0x00004000ULL
#define VM_TEST_READ_ONLY 0x00010000ULL
#define VM_TEST_COPY_LENGTH 5000
#define VM_TEST_STRING_LENGTH 48
#define MINIRV_QEMU_TEST_ADDRESS 0x00100000ULL
#define MINIRV_QEMU_TEST_PASS 0x00005555U
#define MINIRV_QEMU_TEST_FAIL 0x00013333U
#define QEMU_CLINT_START 0x02000000ULL
#define QEMU_PLIC_LAST_PAGE 0x0ffff000ULL
#define QEMU_UART_START 0x10000000ULL
#define QEMU_VIRTIO_START 0x10001000ULL

static volatile u64 vm_test_start;
static volatile u64 vm_test_cpus_ready;
static volatile u64 vm_test_failures;
static u8 vm_test_source[VM_TEST_COPY_LENGTH];
static u8 vm_test_destination[VM_TEST_COPY_LENGTH];
static char vm_test_string_source[VM_TEST_STRING_LENGTH];
static char vm_test_string_destination[VM_TEST_STRING_LENGTH];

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
      : "r"(&vm_test_failures), "r"(failure_mask)
      : "memory");

  (void)previous;
}

__attribute__((noreturn))
static void finish_test(i32 failed)
{
  volatile u32 *test_device =
      (volatile u32 *)(vaddr_t)MINIRV_QEMU_TEST_ADDRESS;

  vm_cpu_disable();
  riscv_memory_fence();
  *test_device = failed ? MINIRV_QEMU_TEST_FAIL : MINIRV_QEMU_TEST_PASS;
  riscv_memory_fence();

  for (;;) {
    riscv_wait_for_interrupt();
  }
}

static void validate_kernel_mappings(void)
{
  const vaddr_t device_addresses[] = {
    QEMU_CLINT_START,
    QEMU_PLIC_LAST_PAGE,
    QEMU_UART_START,
    QEMU_VIRTIO_START
  };
  paddr_t physical;
  u64 permissions;
  usize index;

  if (vm_kernel_query(
          (vaddr_t)__text_start,
          &physical,
          &permissions) != MINIRV_OK ||
      physical != (paddr_t)(vaddr_t)__text_start ||
      (permissions & (VM_PAGE_READ | VM_PAGE_EXECUTE)) !=
          (VM_PAGE_READ | VM_PAGE_EXECUTE) ||
      (permissions & (VM_PAGE_WRITE | VM_PAGE_USER)) != 0) {
    record_failure(1ULL << 0);
  }

  if ((vaddr_t)__rodata_end > (vaddr_t)__rodata_start &&
      (vm_kernel_query(
           (vaddr_t)__rodata_start,
           &physical,
           &permissions) != MINIRV_OK ||
       (permissions & VM_PAGE_READ) == 0 ||
       (permissions & (VM_PAGE_WRITE | VM_PAGE_EXECUTE | VM_PAGE_USER)) !=
           0)) {
    record_failure(1ULL << 1);
  }

  if (vm_kernel_query(
          (vaddr_t)__data_start,
          &physical,
          &permissions) != MINIRV_OK ||
      (permissions & (VM_PAGE_READ | VM_PAGE_WRITE)) !=
          (VM_PAGE_READ | VM_PAGE_WRITE) ||
      (permissions & (VM_PAGE_EXECUTE | VM_PAGE_USER)) != 0) {
    record_failure(1ULL << 2);
  }

  for (index = 0;
       index < sizeof(device_addresses) / sizeof(device_addresses[0]);
       ++index) {
    if (vm_kernel_query(
            device_addresses[index],
            &physical,
            &permissions) != MINIRV_OK ||
        physical != (paddr_t)device_addresses[index] ||
        (permissions & (VM_PAGE_READ | VM_PAGE_WRITE)) !=
            (VM_PAGE_READ | VM_PAGE_WRITE) ||
        (permissions & (VM_PAGE_EXECUTE | VM_PAGE_USER)) != 0) {
      record_failure(1ULL << 21);
    }
  }
}

static void fill_test_data(void)
{
  usize index;

  for (index = 0; index < VM_TEST_COPY_LENGTH; ++index) {
    vm_test_source[index] = (u8)((index * 37ULL + 11ULL) & 0xffULL);
    vm_test_destination[index] = 0;
  }

  for (index = 0; index < VM_TEST_STRING_LENGTH - 1; ++index) {
    vm_test_string_source[index] =
        (char)('A' + (char)(index % 26ULL));
    vm_test_string_destination[index] = 0;
  }

  vm_test_string_source[VM_TEST_STRING_LENGTH - 1] = '\0';
  vm_test_string_destination[VM_TEST_STRING_LENGTH - 1] = '\0';
}

static void validate_user_address_space(void)
{
  u64 initial_free_pages = memory_free_pages();
  struct address_space *space = address_space_create();
  vaddr_t copy_address =
      VM_TEST_USER_BASE + MINIRV_PAGE_SIZE - 100ULL;
  vaddr_t string_address =
      VM_TEST_USER_BASE + 2ULL * MINIRV_PAGE_SIZE - 16ULL;
  void *read_only_page;
  void *duplicate_page;
  u64 index;

  if (space == (struct address_space *)0) {
    record_failure(1ULL << 3);
    return;
  }

  if (address_space_allocate_user(
          space,
          VM_TEST_USER_BASE,
          3ULL * MINIRV_PAGE_SIZE,
          VM_PAGE_READ | VM_PAGE_WRITE) != MINIRV_OK) {
    record_failure(1ULL << 4);
    address_space_destroy(space);
    return;
  }

  fill_test_data();

  if (copy_to_user(
          space,
          copy_address,
          vm_test_source,
          VM_TEST_COPY_LENGTH) != MINIRV_OK ||
      copy_from_user(
          space,
          vm_test_destination,
          copy_address,
          VM_TEST_COPY_LENGTH) != MINIRV_OK) {
    record_failure(1ULL << 5);
  }

  for (index = 0; index < VM_TEST_COPY_LENGTH; ++index) {
    if (vm_test_source[index] != vm_test_destination[index]) {
      record_failure(1ULL << 6);
      break;
    }
  }

  if (copy_to_user(
          space,
          string_address,
          vm_test_string_source,
          VM_TEST_STRING_LENGTH) != MINIRV_OK ||
      copy_string_from_user(
          space,
          vm_test_string_destination,
          string_address,
          VM_TEST_STRING_LENGTH) != MINIRV_OK) {
    record_failure(1ULL << 7);
  }

  for (index = 0; index < VM_TEST_STRING_LENGTH; ++index) {
    if (vm_test_string_source[index] !=
        vm_test_string_destination[index]) {
      record_failure(1ULL << 8);
      break;
    }
  }

  read_only_page = page_alloc();
  if (read_only_page == (void *)0) {
    record_failure(1ULL << 9);
  } else {
    ((u8 *)read_only_page)[0] = 0x5a;
    if (address_space_map_page(
            space,
            VM_TEST_READ_ONLY,
            (paddr_t)(vaddr_t)read_only_page,
            VM_PAGE_READ | VM_PAGE_USER,
            1) != MINIRV_OK) {
      record_failure(1ULL << 10);
      page_free(read_only_page);
    } else {
      u8 value = 0;
      u8 replacement = 0xa5;

      if (copy_from_user(
              space, &value, VM_TEST_READ_ONLY, 1) != MINIRV_OK ||
          value != 0x5a) {
        record_failure(1ULL << 11);
      }

      if (copy_to_user(
              space,
              VM_TEST_READ_ONLY,
              &replacement,
              1) != MINIRV_EFAULT) {
        record_failure(1ULL << 12);
      }
    }
  }

  if (copy_from_user(
          space,
          vm_test_destination,
          0x00020000ULL,
          8) != MINIRV_EFAULT ||
      copy_to_user(
          space,
          VM_SV39_MAX_USER_ADDRESS - 4ULL,
          vm_test_source,
          8) != MINIRV_EFAULT) {
    record_failure(1ULL << 13);
  }

  duplicate_page = page_alloc();
  if (duplicate_page == (void *)0) {
    record_failure(1ULL << 14);
  } else {
    if (address_space_map_page(
            space,
            VM_TEST_USER_BASE,
            (paddr_t)(vaddr_t)duplicate_page,
            VM_PAGE_READ | VM_PAGE_USER,
            1) != MINIRV_EEXIST) {
      record_failure(1ULL << 15);
    }
    page_free(duplicate_page);
  }

  if (address_space_map_page(
          space,
          0x00030000ULL,
          MINIRV_MEMORY_PHYSICAL_START,
          VM_PAGE_WRITE | VM_PAGE_USER,
          0) != MINIRV_EINVAL) {
    record_failure(1ULL << 16);
  }

  for (index = 0; index < VM_TEST_STRING_LENGTH; ++index) {
    vm_test_string_source[index] = 'X';
  }
  if (copy_to_user(
          space,
          VM_TEST_USER_BASE,
          vm_test_string_source,
          VM_TEST_STRING_LENGTH) != MINIRV_OK ||
      copy_string_from_user(
          space,
          vm_test_string_destination,
          VM_TEST_USER_BASE,
          VM_TEST_STRING_LENGTH) != MINIRV_EINVAL) {
    record_failure(1ULL << 17);
  }

  address_space_destroy(space);

  if (memory_free_pages() != initial_free_pages) {
    record_failure(1ULL << 18);
  }
}

__attribute__((noreturn))
void kernel_main(u64 hart_id, paddr_t device_tree_address)
{
  if (hart_id >= MINIRV_VM_TEST_HARTS ||
      device_tree_address == 0) {
    finish_test(1);
  }

  sync_cpu_init();

  if (hart_id == 0) {
    memory_system_init();
    vm_system_init();
    riscv_memory_fence();
    vm_test_start = 1;
  } else {
    while (vm_test_start == 0) {
      __asm__ volatile("nop");
    }
    riscv_memory_fence();
  }

  vm_cpu_init();

  if ((riscv_read_satp() >> 60ULL) != VM_SV39_MODE) {
    record_failure(1ULL << 19);
  }

  (void)atomic_add(&vm_test_cpus_ready, 1);

  if (hart_id == 0) {
    while (vm_test_cpus_ready != MINIRV_VM_TEST_HARTS) {
      __asm__ volatile("nop");
    }

    riscv_memory_fence();
    validate_kernel_mappings();
    validate_user_address_space();

#ifdef MINIRV_VM_TEST_FORCE_FAILURE
    record_failure(1ULL << 20);
#endif

    finish_test(vm_test_failures != 0);
  }

  for (;;) {
    riscv_wait_for_interrupt();
  }
}
