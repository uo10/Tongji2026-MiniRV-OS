#include "memory_internal.h"
#include "../../../boot/include/linker_symbols.h"
#include "../../include/api/core/memory.h"
#include "../arch/riscv/csr.h"

#define MEMORY_PUBLIC __attribute__((section(".text.memory.public")))

struct free_page {
  struct free_page *next;
};

struct physical_memory_state {
  volatile u32 lock;
  volatile u32 initialized;
  struct free_page *free_list;
  paddr_t managed_start;
  paddr_t managed_end;
  u64 total_pages;
  u64 free_pages;
  u64 allocated_bitmap[MINIRV_MEMORY_BITMAP_WORDS];
};

static struct physical_memory_state memory_state;

static paddr_t align_up_page(paddr_t address)
{
  return (address + MINIRV_PAGE_SIZE - 1ULL) &
         ~(MINIRV_PAGE_SIZE - 1ULL);
}

static u64 page_index(paddr_t address)
{
  return (address - MINIRV_MEMORY_PHYSICAL_START) / MINIRV_PAGE_SIZE;
}

static int bitmap_test(u64 index)
{
  u64 word = index / 64ULL;
  u64 bit = index % 64ULL;
  return (memory_state.allocated_bitmap[word] & (1ULL << bit)) != 0;
}

static void bitmap_set(u64 index)
{
  u64 word = index / 64ULL;
  u64 bit = index % 64ULL;
  memory_state.allocated_bitmap[word] |= 1ULL << bit;
}

static void bitmap_clear(u64 index)
{
  u64 word = index / 64ULL;
  u64 bit = index % 64ULL;
  memory_state.allocated_bitmap[word] &= ~(1ULL << bit);
}

static void memory_lock_acquire(void)
{
  u32 previous;
  u32 locked = 1;

  do {
    __asm__ volatile(
        "amoswap.w.aq %0, %2, (%1)"
        : "=r"(previous)
        : "r"(&memory_state.lock), "r"(locked)
        : "memory");
  } while (previous != 0);
}

static void memory_lock_release(void)
{
  __asm__ volatile(
      "amoswap.w.rl zero, zero, (%0)"
      :
      : "r"(&memory_state.lock)
      : "memory");
}

__attribute__((noreturn))
static void memory_fail_stop(void)
{
  __asm__ volatile("ebreak");

  for (;;) {
    riscv_wait_for_interrupt();
  }
}

static void zero_page(void *page)
{
  u64 *words = (u64 *)page;
  usize index;

  for (index = 0; index < MINIRV_PAGE_SIZE / sizeof(u64); ++index) {
    words[index] = 0;
  }
}

MEMORY_PUBLIC
void memory_system_init(void)
{
  paddr_t address;
  paddr_t kernel_end = (paddr_t)(vaddr_t)__kernel_end;
  u64 bitmap_index;

  if (memory_state.initialized != 0) {
    memory_fail_stop();
  }

  memory_state.lock = 0;
  memory_state.free_list = (struct free_page *)0;
  memory_state.managed_start = align_up_page(kernel_end);
  memory_state.managed_end = MINIRV_MEMORY_PHYSICAL_END;
  memory_state.total_pages = MINIRV_MEMORY_TOTAL_PAGES;
  memory_state.free_pages = 0;

  if (memory_state.managed_start < MINIRV_MEMORY_PHYSICAL_START ||
      memory_state.managed_start >= memory_state.managed_end) {
    memory_fail_stop();
  }

  for (bitmap_index = 0;
       bitmap_index < MINIRV_MEMORY_BITMAP_WORDS;
       ++bitmap_index) {
    memory_state.allocated_bitmap[bitmap_index] = ~0ULL;
  }

  address = memory_state.managed_end;
  while (address > memory_state.managed_start) {
    struct free_page *page;
    u64 index;

    address -= MINIRV_PAGE_SIZE;
    page = (struct free_page *)(vaddr_t)address;
    index = page_index(address);

    bitmap_clear(index);
    page->next = memory_state.free_list;
    memory_state.free_list = page;
    ++memory_state.free_pages;
  }

  riscv_memory_fence();
  memory_state.initialized = 1;
}

MEMORY_PUBLIC
void *page_alloc(void)
{
  struct free_page *page;
  paddr_t address;
  u64 index;

  if (memory_state.initialized == 0) {
    return (void *)0;
  }

  memory_lock_acquire();
  page = memory_state.free_list;

  if (page == (struct free_page *)0) {
    memory_lock_release();
    return (void *)0;
  }

  memory_state.free_list = page->next;
  address = (paddr_t)(vaddr_t)page;
  index = page_index(address);

  if (bitmap_test(index) != 0 || memory_state.free_pages == 0) {
    memory_fail_stop();
  }

  bitmap_set(index);
  --memory_state.free_pages;
  memory_lock_release();

  zero_page(page);
  return page;
}

MEMORY_PUBLIC
void page_free(void *page)
{
  paddr_t address = (paddr_t)(vaddr_t)page;
  struct free_page *free_page;
  u64 index;

  if (memory_state.initialized == 0 ||
      page == (void *)0 ||
      (address & (MINIRV_PAGE_SIZE - 1ULL)) != 0 ||
      address < memory_state.managed_start ||
      address >= memory_state.managed_end) {
    memory_fail_stop();
  }

  index = page_index(address);
  memory_lock_acquire();

  if (bitmap_test(index) == 0) {
    memory_fail_stop();
  }

  free_page = (struct free_page *)page;
  free_page->next = memory_state.free_list;
  memory_state.free_list = free_page;
  bitmap_clear(index);
  ++memory_state.free_pages;

  memory_lock_release();
}

MEMORY_PUBLIC
u64 memory_total_pages(void)
{
  if (memory_state.initialized == 0) {
    return 0;
  }

  return memory_state.total_pages;
}

MEMORY_PUBLIC
u64 memory_free_pages(void)
{
  u64 free_pages;

  if (memory_state.initialized == 0) {
    return 0;
  }

  memory_lock_acquire();
  free_pages = memory_state.free_pages;
  memory_lock_release();

  return free_pages;
}
