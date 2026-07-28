#include "../memory_internal.h"
#include "../../../../boot/include/linker_symbols.h"
#include "../../../include/api/core/memory.h"
#include "../../arch/riscv/csr.h"
#include "../../sync/sync_internal.h"

#ifndef MINIRV_MEMORY_TEST_HARTS
#define MINIRV_MEMORY_TEST_HARTS 4
#endif

#define MINIRV_MEMORY_TEST_PAGES_PER_HART 32
#define MINIRV_MEMORY_TEST_TOTAL_PAGES \
  (MINIRV_MEMORY_TEST_HARTS * MINIRV_MEMORY_TEST_PAGES_PER_HART)
#define MINIRV_QEMU_TEST_ADDRESS 0x00100000ULL
#define MINIRV_QEMU_TEST_PASS 0x00005555U
#define MINIRV_QEMU_TEST_FAIL 0x00013333U

static volatile u64 memory_test_start;
static volatile u64 memory_test_alloc_arrived;
static volatile u64 memory_test_validation_done;
static volatile u64 memory_test_free_arrived;
static volatile u64 memory_test_failures;
static volatile u64 memory_test_initial_free_pages;
static void *memory_test_pages[MINIRV_MEMORY_TEST_TOTAL_PAGES];
static void *memory_test_exhausted_pages[MINIRV_MEMORY_TOTAL_PAGES];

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
      : "r"(&memory_test_failures), "r"(failure_mask)
      : "memory");

  (void)previous;
}

static paddr_t align_up_page(paddr_t address)
{
  return (address + MINIRV_PAGE_SIZE - 1ULL) &
         ~(MINIRV_PAGE_SIZE - 1ULL);
}

static int page_is_zero(const void *page)
{
  const u64 *words = (const u64 *)page;
  usize index;

  for (index = 0; index < MINIRV_PAGE_SIZE / sizeof(u64); ++index) {
    if (words[index] != 0) {
      return 0;
    }
  }

  return 1;
}

__attribute__((noreturn))
static void finish_test(i32 failed)
{
  volatile u32 *test_device =
      (volatile u32 *)(vaddr_t)MINIRV_QEMU_TEST_ADDRESS;

  riscv_memory_fence();
  *test_device = failed ? MINIRV_QEMU_TEST_FAIL : MINIRV_QEMU_TEST_PASS;
  riscv_memory_fence();

  for (;;) {
    riscv_wait_for_interrupt();
  }
}

static void validate_allocations(void)
{
  paddr_t managed_start =
      align_up_page((paddr_t)(vaddr_t)__kernel_end);
  u64 first;

  if (memory_total_pages() != MINIRV_MEMORY_TOTAL_PAGES) {
    record_failure(1ULL << 0);
  }

  if (memory_free_pages() !=
      memory_test_initial_free_pages - MINIRV_MEMORY_TEST_TOTAL_PAGES) {
    record_failure(1ULL << 1);
  }

  for (first = 0; first < MINIRV_MEMORY_TEST_TOTAL_PAGES; ++first) {
    paddr_t address = (paddr_t)(vaddr_t)memory_test_pages[first];
    u64 second;

    if (memory_test_pages[first] == (void *)0 ||
        (address & (MINIRV_PAGE_SIZE - 1ULL)) != 0 ||
        address < managed_start ||
        address >= MINIRV_MEMORY_PHYSICAL_END) {
      record_failure(1ULL << 2);
    }

    for (second = first + 1;
         second < MINIRV_MEMORY_TEST_TOTAL_PAGES;
         ++second) {
      if (memory_test_pages[first] == memory_test_pages[second]) {
        record_failure(1ULL << 3);
      }
    }
  }
}

static void validate_exhaustion(void)
{
  u64 allocated = 0;
  u64 index;
  void *unexpected_page;

  while (allocated < MINIRV_MEMORY_TOTAL_PAGES) {
    void *page = page_alloc();

    if (page == (void *)0) {
      break;
    }

    memory_test_exhausted_pages[allocated] = page;
    ++allocated;
  }

  if (allocated != memory_test_initial_free_pages) {
    record_failure(1ULL << 10);
  }

  if (memory_free_pages() != 0) {
    record_failure(1ULL << 11);
  }

  unexpected_page = page_alloc();
  if (unexpected_page != (void *)0) {
    record_failure(1ULL << 12);
    page_free(unexpected_page);
  }

  for (index = 0; index < allocated; ++index) {
    page_free(memory_test_exhausted_pages[index]);
  }

  if (memory_free_pages() != memory_test_initial_free_pages) {
    record_failure(1ULL << 13);
  }
}

__attribute__((noreturn))
void kernel_main(u64 hart_id, paddr_t device_tree_address)
{
  u64 local_index;
  u64 global_start;

  if (hart_id >= MINIRV_MEMORY_TEST_HARTS ||
      device_tree_address == 0) {
    finish_test(1);
  }

  sync_cpu_init();

  if (hart_id == 0) {
    memory_system_init();
    memory_test_initial_free_pages = memory_free_pages();

    if (memory_test_initial_free_pages <=
        MINIRV_MEMORY_TEST_TOTAL_PAGES) {
      record_failure(1ULL << 4);
    }

    riscv_memory_fence();
    memory_test_start = 1;
  } else {
    while (memory_test_start == 0) {
      __asm__ volatile("nop");
    }
    riscv_memory_fence();
  }

  global_start = hart_id * MINIRV_MEMORY_TEST_PAGES_PER_HART;

  for (local_index = 0;
       local_index < MINIRV_MEMORY_TEST_PAGES_PER_HART;
       ++local_index) {
    u64 global_index = global_start + local_index;
    void *page = page_alloc();

    memory_test_pages[global_index] = page;

    if (page == (void *)0) {
      record_failure(1ULL << 5);
      continue;
    }

    if (page_is_zero(page) == 0) {
      record_failure(1ULL << 6);
    }

    ((u64 *)page)[0] = hart_id + 1ULL;
    ((u64 *)page)[MINIRV_PAGE_SIZE / sizeof(u64) - 1ULL] =
        global_index + 1ULL;
  }

  riscv_memory_fence();
  (void)atomic_add(&memory_test_alloc_arrived, 1);

  if (hart_id == 0) {
    while (memory_test_alloc_arrived != MINIRV_MEMORY_TEST_HARTS) {
      __asm__ volatile("nop");
    }

    riscv_memory_fence();
    validate_allocations();

#ifdef MINIRV_MEMORY_TEST_FORCE_FAILURE
    record_failure(1ULL << 7);
#endif

    riscv_memory_fence();
    memory_test_validation_done = 1;
  } else {
    while (memory_test_validation_done == 0) {
      __asm__ volatile("nop");
    }
    riscv_memory_fence();
  }

  for (local_index = 0;
       local_index < MINIRV_MEMORY_TEST_PAGES_PER_HART;
       ++local_index) {
    u64 global_index = global_start + local_index;

    if (memory_test_pages[global_index] != (void *)0) {
      page_free(memory_test_pages[global_index]);
    }
  }

  riscv_memory_fence();
  (void)atomic_add(&memory_test_free_arrived, 1);

  if (hart_id == 0) {
    void *reused_page;

    while (memory_test_free_arrived != MINIRV_MEMORY_TEST_HARTS) {
      __asm__ volatile("nop");
    }

    riscv_memory_fence();

    if (memory_free_pages() != memory_test_initial_free_pages) {
      record_failure(1ULL << 8);
    }

    reused_page = page_alloc();
    if (reused_page == (void *)0 || page_is_zero(reused_page) == 0) {
      record_failure(1ULL << 9);
    } else {
      page_free(reused_page);
    }

    validate_exhaustion();

#ifdef MINIRV_MEMORY_TEST_DOUBLE_FREE
    reused_page = page_alloc();
    if (reused_page == (void *)0) {
      finish_test(1);
    }
    page_free(reused_page);
    page_free(reused_page);
#endif

    finish_test(memory_test_failures != 0);
  }

  for (;;) {
    riscv_wait_for_interrupt();
  }
}
