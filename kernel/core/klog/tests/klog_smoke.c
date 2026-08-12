#include "../klog_internal.h"
#include "../../arch/riscv/csr.h"
#include "../../sync/sync_internal.h"
#include "../../../include/api/core/sync.h"
#include "../../../include/api/io/console.h"
#include "../../../include/base/types.h"

#ifndef MINIRV_KLOG_TEST_HARTS
#define MINIRV_KLOG_TEST_HARTS 4
#endif

#define MINIRV_QEMU_TEST_ADDRESS 0x00100000ULL
#define MINIRV_QEMU_TEST_PASS 0x00005555U
#define MINIRV_QEMU_TEST_FAIL_SIGNATURE 0x00003333U
#define KLOG_TEST_LINES_PER_HART 8U

#if defined(MINIRV_KLOG_TEST_DUPLICATE_INIT) || \
    defined(MINIRV_KLOG_TEST_INVALID_LEVEL) || \
    defined(MINIRV_KLOG_TEST_UNINITIALIZED) || \
    defined(MINIRV_KLOG_TEST_PANIC_LOCKED)
#define MINIRV_KLOG_FAIL_STOP_CASE
#endif

#ifndef MINIRV_KLOG_FAIL_STOP_CASE
static volatile u64 klog_test_ready;
static volatile u64 klog_test_done_harts;
#endif
#ifdef MINIRV_KLOG_TEST_PANIC_LOCKED
static struct spinlock klog_test_lock;
#endif

#ifndef MINIRV_KLOG_FAIL_STOP_CASE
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
#endif

__attribute__((noreturn))
static void wait_forever(void)
{
  (void)riscv_interrupt_disable();
  for (;;) {
    riscv_wait_for_interrupt();
  }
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
  riscv_memory_fence();
  *test_device = result;
  riscv_memory_fence();
  wait_forever();
}

#ifndef MINIRV_KLOG_FAIL_STOP_CASE
static void log_with_va_list(const char *format, ...)
{
  va_list arguments;

  va_start(arguments, format);
  klog_vlog(KLOG_LEVEL_INFO, format, arguments);
  va_end(arguments);
}

static void run_primary_checks(void)
{
  klog_system_init(KLOG_LEVEL_DEBUG);
  klog_log(
      KLOG_LEVEL_DEBUG,
      "format c=%c s=%s d=%d u=%u x=%08x X=%X "
      "p=%p pct=%% i64=%lld u64=%llu size=%llu",
      'Q',
      "mini",
      -42,
      42U,
      42U,
      42U,
      (void *)(vaddr_t)0x1234abcdULL,
      -9223372036854775807LL,
      18446744073709551615ULL,
      (unsigned long long)(usize)4096ULL);
  log_with_va_list("vlog value=%d", 77);

  klog_set_level(KLOG_LEVEL_WARN);
  if (klog_get_level() != KLOG_LEVEL_WARN) {
    finish_test(1);
  }
  klog_log(KLOG_LEVEL_INFO,
           "hidden-level-marker");
  klog_log(KLOG_LEVEL_WARN,
           "visible warning %u", 7U);
  klog_set_level(KLOG_LEVEL_DEBUG);
}
#endif

static void run_fail_stop_case(u64 hart_id)
{
#ifdef MINIRV_KLOG_FAIL_STOP_CASE
  if (hart_id != 0) {
    wait_forever();
  }

  uart_init_early();
#ifdef MINIRV_KLOG_TEST_INVALID_LEVEL
  klog_system_init((enum klog_level)99);
#elif defined(MINIRV_KLOG_TEST_UNINITIALIZED)
  klog_log(KLOG_LEVEL_INFO, "uninitialized");
#else
  klog_system_init(KLOG_LEVEL_INFO);
#ifdef MINIRV_KLOG_TEST_DUPLICATE_INIT
  klog_system_init(KLOG_LEVEL_INFO);
#elif defined(MINIRV_KLOG_TEST_PANIC_LOCKED)
  spinlock_init(&klog_test_lock, "klog-test");
  spinlock_acquire(&klog_test_lock);
  panic("held-lock panic value=%u", 7U);
#endif
#endif
  finish_test(1);
#else
  (void)hart_id;
#endif
}

__attribute__((noreturn))
void kernel_main(u64 hart_id, paddr_t device_tree_address)
{
#ifndef MINIRV_KLOG_FAIL_STOP_CASE
  u32 sequence;
#endif

  if (hart_id >= MINIRV_KLOG_TEST_HARTS ||
      device_tree_address == 0) {
    wait_forever();
  }

  sync_cpu_init();
  run_fail_stop_case(hart_id);

#ifndef MINIRV_KLOG_FAIL_STOP_CASE
  if (hart_id == 0) {
    uart_init_early();
    run_primary_checks();
    riscv_memory_fence();
    klog_test_ready = 1;
  } else {
    while (klog_test_ready == 0) {
      __asm__ volatile("nop");
    }
    riscv_memory_fence();
  }

  for (sequence = 0;
       sequence < KLOG_TEST_LINES_PER_HART;
       ++sequence) {
    klog_log(KLOG_LEVEL_INFO,
             "worker hart=%llu seq=%u",
             (unsigned long long)hart_id,
             sequence);
  }

  (void)atomic_add(&klog_test_done_harts, 1);
  if (hart_id == 0) {
    while (klog_test_done_harts !=
           MINIRV_KLOG_TEST_HARTS) {
      __asm__ volatile("nop");
    }
    riscv_memory_fence();
    klog_log(KLOG_LEVEL_ERROR,
             "klog smoke complete");
#ifdef MINIRV_KLOG_TEST_FORCE_FAILURE
    finish_test(1);
#else
    finish_test(0);
#endif
  }
#endif

  wait_forever();
}
