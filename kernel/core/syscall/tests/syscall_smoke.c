#include "../syscall_internal.h"
#include "../../../include/api/core/memory.h"
#include "../../../include/api/core/syscall.h"
#include "../../../include/api/core/usercopy.h"
#include "../../../include/base/constants.h"
#include "../../../include/base/error.h"
#include "../../arch/riscv/csr.h"
#include "../../sync/sync_internal.h"
#include "../../vm/vm_internal.h"

#ifndef MINIRV_SYSCALL_TEST_HARTS
#define MINIRV_SYSCALL_TEST_HARTS 4
#endif

#define SYSCALL_TEST_FIRST_ID 32U
#define SYSCALL_TEST_SHARED_ID 48U
#define SYSCALL_TEST_FAULT_ID 49U
#define SYSCALL_TEST_REENTRANT_ID 50U
#define SYSCALL_TEST_NESTED_ID 51U
#define SYSCALL_TEST_MIGRATION_ID 52U
#define SYSCALL_TEST_USER_BASE 0x00004000ULL
#define SYSCALL_TEST_STRING_STRIDE 32ULL
#define SYSCALL_TEST_RETURN_BASE 0x600
#define SYSCALL_TEST_FAULT_RETURN 0x700
#define SYSCALL_TEST_NESTED_RETURN 0x710
#define SYSCALL_TEST_MIGRATION_RETURN 0x720
#define MINIRV_QEMU_TEST_ADDRESS 0x00100000ULL
#define MINIRV_QEMU_TEST_PASS 0x00005555U
#define MINIRV_QEMU_TEST_FAIL 0x00013333U

static const char expected_strings
    [MINIRV_SYSCALL_TEST_HARTS][16] = {
  "hart-zero",
  "hart-one",
  "hart-two",
  "hart-three"
};

static volatile u64 syscall_test_start;
static volatile u64 syscall_test_registered;
static volatile u64 syscall_test_dispatch_start;
static volatile u64 syscall_test_arrived;
static volatile u64 syscall_test_failures;
static volatile u64 syscall_test_migration_ready;
static volatile u64 syscall_test_migration_done;
static volatile u64 shared_register_successes;
static volatile u64 shared_register_duplicates;
static struct address_space *test_address_space;
static struct syscall_context
    test_contexts[MINIRV_SYSCALL_TEST_HARTS];
static struct syscall_context edge_context;
static struct syscall_context nested_context;
static struct syscall_context migration_context;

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
      : "r"(&syscall_test_failures), "r"(failure_mask)
      : "memory");

  (void)previous;
}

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

  vm_cpu_disable();
  riscv_memory_fence();
  *test_device = failed ? MINIRV_QEMU_TEST_FAIL
                        : MINIRV_QEMU_TEST_PASS;
  riscv_memory_fence();

  for (;;) {
    riscv_wait_for_interrupt();
  }
}

static usize string_length_with_null(const char *string)
{
  usize length = 1;

  while (*string != '\0') {
    ++length;
    ++string;
  }

  return length;
}

static i32 strings_equal(const char *left,
                         const char *right)
{
  while (*left != '\0' && *right != '\0') {
    if (*left != *right) {
      return 0;
    }

    ++left;
    ++right;
  }

  return *left == *right;
}

static vaddr_t string_address_for_hart(u32 hart_id)
{
  return SYSCALL_TEST_USER_BASE +
         (vaddr_t)hart_id * SYSCALL_TEST_STRING_STRIDE;
}

static i64 nested_context_handler(void)
{
  i32 value = 0;

  if (syscall_get_i32(0, &value) != MINIRV_OK ||
      value != 1234) {
    record_failure(1ULL << 20);
    return MINIRV_EINVAL;
  }

  return SYSCALL_TEST_NESTED_RETURN;
}

static i64 migration_handler(void)
{
  i32 value = 0;

  if (riscv_read_hart_id() != 1 ||
      syscall_get_i32(0, &value) != MINIRV_OK ||
      value != 5678) {
    record_failure(1ULL << 24);
    return MINIRV_EINVAL;
  }

  return SYSCALL_TEST_MIGRATION_RETURN;
}

static i64 validating_handler(void)
{
  u32 hart_id = (u32)riscv_read_hart_id();
  i32 integer_argument = 0;
  vaddr_t address_argument = 0;
  char string_argument[16];
  struct syscall_context *suspended_context;

  if (hart_id >= MINIRV_SYSCALL_TEST_HARTS) {
    record_failure(1ULL << 0);
    return MINIRV_EINVAL;
  }

  if (syscall_get_i32(0, &integer_argument) !=
          MINIRV_OK ||
      integer_argument != -200 - (i32)hart_id) {
    record_failure(1ULL << 1);
    return MINIRV_EINVAL;
  }

  if (syscall_get_address(1, &address_argument) !=
          MINIRV_OK ||
      address_argument !=
          0x40000000ULL + (vaddr_t)hart_id) {
    record_failure(1ULL << 2);
    return MINIRV_EINVAL;
  }

  if (syscall_get_string(2,
                         string_argument,
                         sizeof(string_argument)) !=
          MINIRV_OK ||
      strings_equal(string_argument,
                    expected_strings[hart_id]) == 0) {
    record_failure(1ULL << 3);
    return MINIRV_EFAULT;
  }

  if (syscall_get_i32(
          MINIRV_SYSCALL_ARGUMENT_COUNT,
          &integer_argument) != MINIRV_EINVAL ||
      syscall_get_i32(0, (i32 *)0) !=
          MINIRV_EINVAL ||
      syscall_get_address(-1, &address_argument) !=
          MINIRV_EINVAL ||
      syscall_get_address(0, (vaddr_t *)0) !=
          MINIRV_EINVAL ||
      syscall_get_string(2, (char *)0, 1) !=
          MINIRV_EINVAL ||
      syscall_get_string(2, string_argument, 0) !=
          MINIRV_EINVAL) {
    record_failure(1ULL << 4);
    return MINIRV_EINVAL;
  }

  if (hart_id == 0) {
    nested_context.arguments[0] = 1234;
    nested_context.syscall_id = SYSCALL_TEST_NESTED_ID;
    nested_context.address_space =
        (struct address_space *)0;

    suspended_context = syscall_context_suspend();
    if (suspended_context != &test_contexts[hart_id]) {
      record_failure(1ULL << 23);
      return MINIRV_EINVAL;
    }

    syscall_context_begin(&nested_context);
    syscall_dispatch();
    syscall_context_end();
    syscall_context_resume(suspended_context);

    if (nested_context.return_value !=
            SYSCALL_TEST_NESTED_RETURN ||
        syscall_get_i32(0, &integer_argument) !=
            MINIRV_OK ||
        integer_argument != -200) {
      record_failure(1ULL << 21);
      return MINIRV_EINVAL;
    }
  }

  return SYSCALL_TEST_RETURN_BASE + (i64)hart_id;
}

static i64 fault_checking_handler(void)
{
  char buffer[8];

  if (syscall_get_string(2, buffer, sizeof(buffer)) !=
      MINIRV_EFAULT) {
    record_failure(1ULL << 5);
    return MINIRV_EINVAL;
  }

  return SYSCALL_TEST_FAULT_RETURN;
}

#ifdef MINIRV_SYSCALL_TEST_REENTRANT
static i64 reentrant_handler(void)
{
  syscall_dispatch();
  return MINIRV_ENOSYS;
}
#endif

static void prepare_user_strings(void)
{
  u32 hart_id;

  test_address_space = address_space_create();
  if (test_address_space == (struct address_space *)0) {
    record_failure(1ULL << 6);
    return;
  }

  if (address_space_allocate_user(
          test_address_space,
          SYSCALL_TEST_USER_BASE,
          MINIRV_PAGE_SIZE,
          VM_PAGE_READ | VM_PAGE_WRITE) != MINIRV_OK) {
    record_failure(1ULL << 7);
    return;
  }

  for (hart_id = 0;
       hart_id < MINIRV_SYSCALL_TEST_HARTS;
       ++hart_id) {
    if (copy_to_user(
            test_address_space,
            string_address_for_hart(hart_id),
            expected_strings[hart_id],
            string_length_with_null(
                expected_strings[hart_id])) != MINIRV_OK) {
      record_failure(1ULL << 8);
    }
  }
}

static void register_concurrently(u32 hart_id)
{
  i32 result = syscall_register(
      SYSCALL_TEST_SHARED_ID,
      validating_handler);

  if (result == MINIRV_OK) {
    (void)atomic_add(&shared_register_successes, 1);
  } else if (result == MINIRV_EEXIST) {
    (void)atomic_add(&shared_register_duplicates, 1);
  } else {
    record_failure(1ULL << 9);
  }

  if (syscall_register(
          SYSCALL_TEST_FIRST_ID + hart_id,
          validating_handler) != MINIRV_OK) {
    record_failure(1ULL << 10);
  }
}

static void dispatch_on_current_hart(u32 hart_id)
{
  struct syscall_context *context =
      &test_contexts[hart_id];
  i32 outside_value = 0;

  context->arguments[0] =
      (u64)(i64)(-200 - (i32)hart_id);
  context->arguments[1] =
      0x40000000ULL + (u64)hart_id;
  context->arguments[2] =
      string_address_for_hart(hart_id);
  context->syscall_id =
      SYSCALL_TEST_FIRST_ID + hart_id;
  context->address_space = test_address_space;

  syscall_context_begin(context);
  syscall_dispatch();
  syscall_context_end();

  if (context->return_value !=
          SYSCALL_TEST_RETURN_BASE + (i64)hart_id) {
    record_failure(1ULL << 11);
  }

  if (syscall_get_i32(0, &outside_value) !=
      MINIRV_EBUSY) {
    record_failure(1ULL << 12);
  }
}

static void validate_registration_contract(void)
{
  if (shared_register_successes != 1 ||
      shared_register_duplicates !=
          MINIRV_SYSCALL_TEST_HARTS - 1ULL) {
    record_failure(1ULL << 13);
  }

  if (syscall_register(0, validating_handler) !=
          MINIRV_EINVAL ||
      syscall_register(MINIRV_MAX_SYSCALLS,
                       validating_handler) !=
          MINIRV_EINVAL ||
      syscall_register(SYSCALL_TEST_FAULT_ID,
                       (syscall_handler_t)0) !=
          MINIRV_EINVAL ||
      syscall_register(SYSCALL_TEST_FIRST_ID,
                       validating_handler) !=
          MINIRV_EEXIST) {
    record_failure(1ULL << 14);
  }

  if (syscall_register(SYSCALL_TEST_FAULT_ID,
                       fault_checking_handler) !=
      MINIRV_OK) {
    record_failure(1ULL << 15);
  }

  if (syscall_register(SYSCALL_TEST_NESTED_ID,
                       nested_context_handler) !=
      MINIRV_OK) {
    record_failure(1ULL << 22);
  }

  if (syscall_register(SYSCALL_TEST_MIGRATION_ID,
                       migration_handler) !=
      MINIRV_OK) {
    record_failure(1ULL << 25);
  }
}

static void validate_cross_hart_context_handoff(u32 hart_id)
{
  if (hart_id == 0) {
    struct syscall_context *suspended_context;

    migration_context.arguments[0] = 5678;
    migration_context.syscall_id =
        SYSCALL_TEST_MIGRATION_ID;
    migration_context.address_space =
        (struct address_space *)0;

    syscall_context_begin(&migration_context);
    suspended_context = syscall_context_suspend();
    if (suspended_context != &migration_context) {
      record_failure(1ULL << 26);
      return;
    }

    riscv_memory_fence();
    syscall_test_migration_ready = 1;

    while (syscall_test_migration_done == 0) {
      __asm__ volatile("nop");
    }

    riscv_memory_fence();
    if (migration_context.return_value !=
        SYSCALL_TEST_MIGRATION_RETURN) {
      record_failure(1ULL << 27);
    }
  } else if (hart_id == 1) {
    while (syscall_test_migration_ready == 0) {
      __asm__ volatile("nop");
    }

    riscv_memory_fence();
    syscall_context_resume(&migration_context);
    syscall_dispatch();
    syscall_context_end();
    riscv_memory_fence();
    syscall_test_migration_done = 1;
  }
}

static void validate_unknown_and_fault_dispatch(void)
{
  edge_context.syscall_id = MINIRV_MAX_SYSCALLS + 1ULL;
  edge_context.address_space = test_address_space;

  syscall_context_begin(&edge_context);
  syscall_dispatch();
  syscall_context_end();

  if (edge_context.return_value != MINIRV_ENOSYS) {
    record_failure(1ULL << 16);
  }

  edge_context.arguments[2] =
      SYSCALL_TEST_USER_BASE + 2ULL * MINIRV_PAGE_SIZE;
  edge_context.syscall_id = SYSCALL_TEST_FAULT_ID;
  edge_context.address_space = test_address_space;

  syscall_context_begin(&edge_context);
  syscall_dispatch();
  syscall_context_end();

  if (edge_context.return_value !=
      SYSCALL_TEST_FAULT_RETURN) {
    record_failure(1ULL << 17);
  }

  edge_context.address_space = (struct address_space *)0;

  syscall_context_begin(&edge_context);
  syscall_dispatch();
  syscall_context_end();

  if (edge_context.return_value !=
      SYSCALL_TEST_FAULT_RETURN) {
    record_failure(1ULL << 18);
  }
}

__attribute__((noreturn))
void kernel_main(u64 hart_id, paddr_t device_tree_address)
{
  if (hart_id >= MINIRV_SYSCALL_TEST_HARTS ||
      device_tree_address == 0) {
    wait_forever();
  }

  sync_cpu_init();

#ifdef MINIRV_SYSCALL_TEST_UNINITIALIZED
  if (hart_id == 0) {
    (void)syscall_register(SYSCALL_TEST_SHARED_ID,
                           validating_handler);
  }
  wait_forever();
#endif

  if (hart_id == 0) {
    memory_system_init();
    vm_system_init();
    syscall_system_init();
    prepare_user_strings();
    riscv_memory_fence();
    syscall_test_start = 1;
  } else {
    while (syscall_test_start == 0) {
      __asm__ volatile("nop");
    }
    riscv_memory_fence();
  }

  vm_cpu_init();

#ifdef MINIRV_SYSCALL_TEST_NO_CONTEXT
  if (hart_id == 0) {
    syscall_dispatch();
  }
  wait_forever();
#endif

#ifdef MINIRV_SYSCALL_TEST_REENTRANT
  if (hart_id == 0) {
    edge_context.syscall_id =
        SYSCALL_TEST_REENTRANT_ID;
    edge_context.address_space = test_address_space;
    if (syscall_register(SYSCALL_TEST_REENTRANT_ID,
                         reentrant_handler) !=
        MINIRV_OK) {
      finish_test(1);
    }
    syscall_context_begin(&edge_context);
    syscall_dispatch();
  }
  wait_forever();
#endif

  register_concurrently((u32)hart_id);
  (void)atomic_add(&syscall_test_registered, 1);

  if (hart_id == 0) {
    while (syscall_test_registered !=
           MINIRV_SYSCALL_TEST_HARTS) {
      __asm__ volatile("nop");
    }

    riscv_memory_fence();
    validate_registration_contract();
    syscall_test_dispatch_start = 1;
  } else {
    while (syscall_test_dispatch_start == 0) {
      __asm__ volatile("nop");
    }
    riscv_memory_fence();
  }

  dispatch_on_current_hart((u32)hart_id);
  validate_cross_hart_context_handoff((u32)hart_id);
  (void)atomic_add(&syscall_test_arrived, 1);

  if (hart_id == 0) {
    while (syscall_test_arrived !=
           MINIRV_SYSCALL_TEST_HARTS) {
      __asm__ volatile("nop");
    }

    riscv_memory_fence();
    validate_unknown_and_fault_dispatch();

#ifdef MINIRV_SYSCALL_TEST_FORCE_FAILURE
    record_failure(1ULL << 19);
#endif

    if (test_address_space !=
        (struct address_space *)0) {
      address_space_destroy(test_address_space);
    }

    finish_test(syscall_test_failures != 0);
  }

  wait_forever();
}
