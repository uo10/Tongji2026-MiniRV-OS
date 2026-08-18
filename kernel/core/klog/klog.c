#include "klog_internal.h"
#include "../arch/riscv/csr.h"
#include "../sync/sync_internal.h"
#include "../../include/api/core/sync.h"
#include "../../include/api/io/console.h"

#define KLOG_PUBLIC \
  __attribute__((section(".text.klog.public")))

enum klog_length {
  KLOG_LENGTH_DEFAULT = 0,
  KLOG_LENGTH_LONG,
  KLOG_LENGTH_LONG_LONG,
  KLOG_LENGTH_SIZE
};

static volatile u32 klog_initialized;
static volatile u32 klog_minimum_level;
static volatile u32 klog_panic_started;
static struct spinlock klog_lock;

static int level_is_valid(enum klog_level level)
{
  return level >= KLOG_LEVEL_DEBUG &&
         level <= KLOG_LEVEL_ERROR;
}

static void put_character(i32 character)
{
  uart_put_char(character);
}

static void put_string(const char *string)
{
  const char *cursor = string;

  if (cursor == (const char *)0) {
    cursor = "(null)";
  }
  while (*cursor != '\0') {
    put_character((i32)*cursor);
    ++cursor;
  }
}

static void put_unsigned(u64 value,
                         u32 base,
                         int uppercase,
                         u32 width,
                         int zero_pad)
{
  char digits[32];
  const char *alphabet = uppercase != 0
      ? "0123456789ABCDEF"
      : "0123456789abcdef";
  u32 count = 0;
  u32 padding;

  do {
    digits[count] = alphabet[value % base];
    value /= base;
    ++count;
  } while (value != 0 && count < sizeof(digits));

  padding = width > count ? width - count : 0;
  while (padding != 0) {
    put_character(zero_pad != 0 ? '0' : ' ');
    --padding;
  }
  while (count != 0) {
    --count;
    put_character(digits[count]);
  }
}

static void put_signed(i64 value,
                       u32 width,
                       int zero_pad)
{
  u64 magnitude;

  if (value < 0) {
    put_character('-');
    if (width != 0) {
      --width;
    }
    magnitude = 0ULL - (u64)value;
  } else {
    magnitude = (u64)value;
  }
  put_unsigned(magnitude, 10U, 0, width, zero_pad);
}

static i64 get_signed_argument(va_list *arguments,
                               enum klog_length length)
{
  if (length == KLOG_LENGTH_LONG) {
    return (i64)va_arg(*arguments, long);
  }
  if (length == KLOG_LENGTH_LONG_LONG) {
    return (i64)va_arg(*arguments, long long);
  }
  if (length == KLOG_LENGTH_SIZE) {
    return (i64)va_arg(*arguments, isize);
  }
  return (i64)va_arg(*arguments, int);
}

static u64 get_unsigned_argument(va_list *arguments,
                                 enum klog_length length)
{
  if (length == KLOG_LENGTH_LONG) {
    return (u64)va_arg(*arguments, unsigned long);
  }
  if (length == KLOG_LENGTH_LONG_LONG) {
    return (u64)va_arg(*arguments, unsigned long long);
  }
  if (length == KLOG_LENGTH_SIZE) {
    return (u64)va_arg(*arguments, usize);
  }
  return (u64)va_arg(*arguments, unsigned int);
}

static void put_formatted(const char *format,
                          va_list arguments)
{
  const char *cursor = format;

  while (*cursor != '\0') {
    enum klog_length length = KLOG_LENGTH_DEFAULT;
    u32 width = 0;
    int zero_pad = 0;
    char specifier;

    if (*cursor != '%') {
      put_character((i32)*cursor);
      ++cursor;
      continue;
    }

    ++cursor;
    if (*cursor == '%') {
      put_character('%');
      ++cursor;
      continue;
    }

    if (*cursor == '0') {
      zero_pad = 1;
      ++cursor;
    }
    while (*cursor >= '0' && *cursor <= '9') {
      u32 digit = (u32)(*cursor - '0');

      if (width <= (64U - digit) / 10U) {
        width = width * 10U + digit;
      } else {
        width = 64U;
      }
      ++cursor;
    }

    if (*cursor == 'l') {
      ++cursor;
      length = KLOG_LENGTH_LONG;
      if (*cursor == 'l') {
        ++cursor;
        length = KLOG_LENGTH_LONG_LONG;
      }
    } else if (*cursor == 'z') {
      ++cursor;
      length = KLOG_LENGTH_SIZE;
    }

    specifier = *cursor;
    if (specifier == '\0') {
      put_character('%');
      break;
    }
    ++cursor;

    if (specifier == 'c') {
      put_character(va_arg(arguments, int));
    } else if (specifier == 's') {
      put_string(va_arg(arguments, const char *));
    } else if (specifier == 'd' || specifier == 'i') {
      put_signed(
          get_signed_argument(&arguments, length),
          width,
          zero_pad);
    } else if (specifier == 'u') {
      put_unsigned(
          get_unsigned_argument(&arguments, length),
          10U,
          0,
          width,
          zero_pad);
    } else if (specifier == 'x' || specifier == 'X') {
      put_unsigned(
          get_unsigned_argument(&arguments, length),
          16U,
          specifier == 'X',
          width,
          zero_pad);
    } else if (specifier == 'p') {
      put_string("0x");
      put_unsigned(
          (u64)(vaddr_t)va_arg(arguments, void *),
          16U,
          0,
          16U,
          1);
    } else {
      put_character('%');
      put_character((i32)specifier);
    }
  }
}

static const char *level_name(enum klog_level level)
{
  if (level == KLOG_LEVEL_DEBUG) {
    return "DEBUG";
  }
  if (level == KLOG_LEVEL_INFO) {
    return "INFO";
  }
  if (level == KLOG_LEVEL_WARN) {
    return "WARN";
  }
  return "ERROR";
}

static u32 atomic_exchange(volatile u32 *address, u32 value)
{
  u32 previous;

  __asm__ volatile(
      "amoswap.w.aq %0, %2, (%1)"
      : "=r"(previous)
      : "r"(address), "r"(value)
      : "memory");
  return previous;
}

__attribute__((noreturn))
static void panic_wait_forever(void)
{
  (void)riscv_interrupt_disable();
  for (;;) {
    riscv_wait_for_interrupt();
  }
}

KLOG_PUBLIC
void klog_system_init(enum klog_level minimum_level)
{
  if (riscv_read_hart_id() != 0 ||
      klog_initialized != 0 ||
      level_is_valid(minimum_level) == 0 ||
      spinlock_held_count() != 0 ||
      interrupt_disable_depth() != 0) {
    panic("invalid klog initialization");
  }

  spinlock_init(&klog_lock, "klog");
  klog_minimum_level = (u32)minimum_level;
  riscv_memory_fence();
  klog_initialized = 1;
}

KLOG_PUBLIC
void klog_set_level(enum klog_level minimum_level)
{
  if (klog_initialized == 0 ||
      level_is_valid(minimum_level) == 0 ||
      spinlock_held_count() != 0 ||
      interrupt_disable_depth() != 0) {
    panic("invalid klog level update");
  }

  spinlock_acquire(&klog_lock);
  klog_minimum_level = (u32)minimum_level;
  riscv_memory_fence();
  spinlock_release(&klog_lock);
}

KLOG_PUBLIC
enum klog_level klog_get_level(void)
{
  enum klog_level level;

  if (klog_initialized == 0 ||
      spinlock_held_count() != 0 ||
      interrupt_disable_depth() != 0) {
    panic("invalid klog level query");
  }

  spinlock_acquire(&klog_lock);
  level = (enum klog_level)klog_minimum_level;
  spinlock_release(&klog_lock);
  return level;
}

KLOG_PUBLIC
void klog_vlog(enum klog_level level,
               const char *format,
               va_list arguments)
{
  if (klog_initialized == 0 ||
      level_is_valid(level) == 0 ||
      format == (const char *)0 ||
      spinlock_held_count() != 0 ||
      interrupt_disable_depth() != 0) {
    panic("invalid klog write");
  }

  spinlock_acquire(&klog_lock);
  if ((u32)level >= klog_minimum_level) {
    put_character('[');
    put_string(level_name(level));
    put_string("] ");
    put_formatted(format, arguments);
    put_character('\n');
  }
  spinlock_release(&klog_lock);
}

KLOG_PUBLIC
void klog_log(enum klog_level level,
              const char *format,
              ...)
{
  va_list arguments;

  va_start(arguments, format);
  klog_vlog(level, format, arguments);
  va_end(arguments);
}

KLOG_PUBLIC
void klog_event(const char *format, ...)
{
  va_list arguments;

  if (klog_initialized == 0 ||
      format == (const char *)0 ||
      spinlock_held_count() != 0 ||
      interrupt_disable_depth() != 0) {
    panic("invalid observability event write");
  }

  va_start(arguments, format);
  spinlock_acquire(&klog_lock);
  put_character(0x1e);
  put_string("@@EVENT ");
  put_formatted(format, arguments);
  put_character(0x1f);
  spinlock_release(&klog_lock);
  va_end(arguments);
}

KLOG_PUBLIC
__attribute__((noreturn, format(printf, 1, 2)))
void panic(const char *format, ...)
{
  va_list arguments;

  (void)riscv_interrupt_disable();
  if (atomic_exchange(&klog_panic_started, 1U) == 0) {
    put_string("[PANIC] hart=");
    put_unsigned(riscv_read_hart_id(), 10U, 0, 0, 0);
    put_string(" ");
    if (format == (const char *)0) {
      put_string("(null)");
    } else {
      va_start(arguments, format);
      put_formatted(format, arguments);
      va_end(arguments);
    }
    put_character('\n');
    riscv_memory_fence();
  }
  panic_wait_forever();
}
