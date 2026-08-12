#include "fork_process_io_double.h"
#include "../../../include/api/core/memory.h"
#include "../../../include/base/constants.h"

#define MINIRV_FORK_TEST_IO_MAGIC 0x464f524b494f3031ULL

struct fork_test_io_record {
  u64 magic;
};

_Static_assert(
    sizeof(struct fork_test_io_record) <= MINIRV_PAGE_SIZE,
    "fork test I/O record must fit in one page");

static volatile u64 fork_io_clone_calls;
static volatile u64 fork_io_create_calls;
static volatile u64 fork_io_destroy_calls;
static volatile u64 fork_io_live_objects;
static volatile u64 fork_io_errors;
static volatile u64 fork_io_fail_clone;
static volatile u64 fork_io_fail_create;

static u64 atomic_add(volatile u64 *address, i64 value)
{
  u64 previous;

  __asm__ volatile(
      "amoadd.d %0, %2, (%1)"
      : "=r"(previous)
      : "r"(address), "r"((u64)value)
      : "memory");

  return previous;
}

static struct process_io *allocate_io_record(void)
{
  struct fork_test_io_record *record =
      (struct fork_test_io_record *)page_alloc();

  if (record == (struct fork_test_io_record *)0) {
    return (struct process_io *)0;
  }

  record->magic = MINIRV_FORK_TEST_IO_MAGIC;
  (void)atomic_add(&fork_io_live_objects, 1);
  return (struct process_io *)record;
}

void fork_test_io_reset(void)
{
  fork_io_create_calls = 0;
  fork_io_clone_calls = 0;
  fork_io_destroy_calls = 0;
  fork_io_live_objects = 0;
  fork_io_errors = 0;
  fork_io_fail_clone = 0;
  fork_io_fail_create = 0;
}

void fork_test_io_fail_next_create(void)
{
  fork_io_fail_create = 1;
}

void fork_test_io_fail_next_clone(void)
{
  fork_io_fail_clone = 1;
}

struct process_io *fork_test_io_create_source(void)
{
  return allocate_io_record();
}

struct process_io *process_io_create(void)
{
  (void)atomic_add(&fork_io_create_calls, 1);
  if (fork_io_fail_create != 0) {
    fork_io_fail_create = 0;
    return (struct process_io *)0;
  }

  return allocate_io_record();
}

struct process_io *process_io_clone(
    const struct process_io *source)
{
  const struct fork_test_io_record *record =
      (const struct fork_test_io_record *)source;

  (void)atomic_add(&fork_io_clone_calls, 1);
  if (record == (const struct fork_test_io_record *)0 ||
      record->magic != MINIRV_FORK_TEST_IO_MAGIC) {
    (void)atomic_add(&fork_io_errors, 1);
    return (struct process_io *)0;
  }

  if (fork_io_fail_clone != 0) {
    fork_io_fail_clone = 0;
    return (struct process_io *)0;
  }

  return allocate_io_record();
}

void process_io_destroy(struct process_io *io)
{
  struct fork_test_io_record *record =
      (struct fork_test_io_record *)io;

  if (record == (struct fork_test_io_record *)0 ||
      record->magic != MINIRV_FORK_TEST_IO_MAGIC) {
    (void)atomic_add(&fork_io_errors, 1);
    return;
  }

  record->magic = 0;
  (void)atomic_add(&fork_io_destroy_calls, 1);
  (void)atomic_add(&fork_io_live_objects, -1);
  page_free(record);
}

u64 fork_test_io_clone_count(void)
{
  return fork_io_clone_calls;
}

u64 fork_test_io_create_count(void)
{
  return fork_io_create_calls;
}

u64 fork_test_io_destroy_count(void)
{
  return fork_io_destroy_calls;
}

u64 fork_test_io_live_count(void)
{
  return fork_io_live_objects;
}

u64 fork_test_io_error_count(void)
{
  return fork_io_errors;
}
