#include "user_trap_internal.h"
#include "trap_frame.h"
#include "trap_internal.h"
#include "../../../boot/include/linker_symbols.h"
#include "../../include/api/core/memory.h"
#include "../../include/api/core/syscall.h"
#include "../../include/api/core/trap.h"
#include "../../include/base/constants.h"
#include "../../include/base/error.h"
#include "../arch/riscv/csr.h"
#include "../interrupt/interrupt_internal.h"
#include "../process/process_internal.h"
#include "../scheduler/scheduler_internal.h"
#include "../sync/sync_internal.h"
#include "../syscall/syscall_internal.h"
#include "../vm/vm_internal.h"
#include "../../../user/include/limits.h"

#define TRAP_USER_PUBLIC \
  __attribute__((section(".text.trap.user.public")))

typedef void (*user_trap_return_function_t)(
    vaddr_t trap_frame_address,
    u64 user_satp);

extern void user_trap_vector(void);
extern void user_trap_return_asm(vaddr_t trap_frame_address,
                                 u64 user_satp);

static volatile u32 trap_user_initialized;

_Static_assert(
    sizeof(struct user_trap_frame) % sizeof(u64) == 0,
    "user Trap frame must be word-copyable");

static void clear_page(void *page)
{
  u64 *words = (u64 *)page;
  usize index;

  for (index = 0;
       index < MINIRV_PAGE_SIZE / sizeof(u64);
       ++index) {
    words[index] = 0;
  }
}

static int permissions_include(u64 permissions,
                               u64 required)
{
  return (permissions & required) == required;
}

static void *suspend_syscall_context(void)
{
  return (void *)syscall_context_suspend();
}

static void resume_syscall_context(void *context)
{
  syscall_context_resume((struct syscall_context *)context);
}

static void discard_syscall_context(void)
{
  syscall_context_discard();
}

static vaddr_t trampoline_alias(vaddr_t physical_symbol)
{
  vaddr_t trampoline_start =
      (vaddr_t)__trampoline_start;
  vaddr_t trampoline_end =
      (vaddr_t)__trampoline_code_end;

  if (physical_symbol < trampoline_start ||
      physical_symbol >= trampoline_end) {
    trap_fail_stop();
  }

  return VM_TRAMPOLINE_ADDRESS +
         (physical_symbol - trampoline_start);
}

static void validate_trampoline_mapping(void)
{
  paddr_t physical_address;
  u64 permissions;

  if ((vaddr_t)__trampoline_start % MINIRV_PAGE_SIZE != 0 ||
      (vaddr_t)__trampoline_end -
              (vaddr_t)__trampoline_start !=
          MINIRV_PAGE_SIZE ||
      (vaddr_t)__trampoline_code_end <=
          (vaddr_t)__trampoline_start ||
      (vaddr_t)__trampoline_code_end >
          (vaddr_t)__trampoline_end ||
      vm_kernel_query(VM_TRAMPOLINE_ADDRESS,
                      &physical_address,
                      &permissions) != MINIRV_OK ||
      physical_address !=
          (paddr_t)(vaddr_t)__trampoline_start ||
      permissions != (VM_PAGE_READ | VM_PAGE_EXECUTE)) {
    trap_fail_stop();
  }

  (void)trampoline_alias((vaddr_t)user_trap_vector);
  (void)trampoline_alias((vaddr_t)user_trap_return_asm);
}

void trap_user_system_init(void)
{
  trap_require_system_initialized();

  if (trap_current_cpu_id() != 0 ||
      trap_user_initialized != 0 ||
      syscall_context_system_ready() == 0 ||
      process_current() != (struct process *)0 ||
      spinlock_held_count() != 0 ||
      interrupt_disable_depth() != 0) {
    trap_fail_stop();
  }

  validate_trampoline_mapping();
  scheduler_register_context_hooks(
      suspend_syscall_context,
      resume_syscall_context,
      discard_syscall_context);

  riscv_memory_fence();
  trap_user_initialized = 1;
}

i32 trap_prepare_process(struct process *process,
                         vaddr_t entry_address,
                         vaddr_t stack_pointer)
{
  struct user_trap_frame *frame;
  struct address_space *space;
  paddr_t physical_address;
  u64 permissions;
  i32 result;

  if (trap_user_initialized == 0 ||
      process == (struct process *)0) {
    return MINIRV_EINVAL;
  }

  spinlock_acquire(&process->lock);
  if (process->state != PROCESS_EMBRYO ||
      process->address_space ==
          (struct address_space *)0 ||
      process->kernel_stack == (void *)0 ||
      process->kernel_stack_top == 0 ||
      process->running_hart != MINIRV_PROCESS_NO_HART ||
      process->scheduler_context_ready != 0 ||
      process->user_trap_ready != 0 ||
      process->user_trap_frame_page != (void *)0) {
    spinlock_release(&process->lock);
    return MINIRV_EBUSY;
  }

  space = process->address_space;
  if (entry_address >= VM_USER_ADDRESS_LIMIT ||
      (entry_address & 1ULL) != 0 ||
      stack_pointer == 0 ||
      stack_pointer > VM_USER_ADDRESS_LIMIT ||
      (stack_pointer & 0xFULL) != 0 ||
      address_space_query(space,
                          entry_address,
                          &physical_address,
                          &permissions) != MINIRV_OK ||
      permissions_include(
          permissions,
          VM_PAGE_USER | VM_PAGE_EXECUTE) == 0 ||
      address_space_query(space,
                          stack_pointer - 1ULL,
                          &physical_address,
                          &permissions) != MINIRV_OK ||
      permissions_include(
          permissions,
          VM_PAGE_USER | VM_PAGE_READ | VM_PAGE_WRITE) == 0) {
    spinlock_release(&process->lock);
    return MINIRV_EFAULT;
  }

  frame = (struct user_trap_frame *)page_alloc();
  if (frame == (struct user_trap_frame *)0) {
    spinlock_release(&process->lock);
    return MINIRV_ENOMEM;
  }

  clear_page(frame);
  result = address_space_map_page(
      space,
      VM_TRAMPOLINE_ADDRESS,
      (paddr_t)(vaddr_t)__trampoline_start,
      VM_PAGE_READ | VM_PAGE_EXECUTE,
      0);
  if (result != MINIRV_OK) {
    page_free(frame);
    spinlock_release(&process->lock);
    return result;
  }

  result = address_space_map_page(
      space,
      VM_TRAP_FRAME_ADDRESS,
      (paddr_t)(vaddr_t)frame,
      VM_PAGE_READ | VM_PAGE_WRITE,
      0);
  if (result != MINIRV_OK) {
    (void)address_space_unmap_page(
        space, VM_TRAMPOLINE_ADDRESS);
    page_free(frame);
    spinlock_release(&process->lock);
    return result;
  }

  frame->user_satp = address_space_satp(space);
  frame->user_program_counter = entry_address;
  frame->sp = stack_pointer;
  frame->syscall.address_space = space;
  frame->syscall.attached_hart =
      MINIRV_SYSCALL_NO_HART;
  frame->magic = MINIRV_TRAP_FRAME_MAGIC_VALUE;
  process->user_trap_frame_page = frame;
  process->user_trap_ready = 1;
  riscv_memory_fence();
  spinlock_release(&process->lock);
  return MINIRV_OK;
}

static void clone_user_trap_frame(
    struct user_trap_frame *destination,
    const struct user_trap_frame *source,
    struct address_space *destination_space)
{
  u64 *destination_words = (u64 *)destination;
  const u64 *source_words = (const u64 *)source;
  usize index;

  for (index = 0;
       index < sizeof(*destination) / sizeof(u64);
       ++index) {
    destination_words[index] = source_words[index];
  }

  destination->kernel_satp = 0;
  destination->kernel_stack_pointer = 0;
  destination->kernel_trap_handler = 0;
  destination->kernel_hart_id =
      MINIRV_PROCESS_NO_HART;
  destination->user_satp =
      address_space_satp(destination_space);
  destination->a0 = 0;
  destination->kernel_global_pointer = 0;

  for (index = 0;
       index < MINIRV_SYSCALL_ARGUMENT_COUNT;
       ++index) {
    destination->syscall.arguments[index] = 0;
  }
  destination->syscall.syscall_id = 0;
  destination->syscall.return_value = 0;
  destination->syscall.address_space =
      destination_space;
  destination->syscall.active = 0;
  destination->syscall.dispatching = 0;
  destination->syscall.attached_hart =
      MINIRV_SYSCALL_NO_HART;
  destination->magic = MINIRV_TRAP_FRAME_MAGIC_VALUE;
}

i32 trap_clone_process(struct process *source,
                       struct process *destination)
{
  struct user_trap_frame *source_frame;
  struct user_trap_frame *destination_frame;
  struct address_space *source_space;
  struct address_space *destination_space;
  paddr_t physical_address;
  u64 permissions;
  i32 result;

  if (trap_user_initialized == 0 ||
      source == (struct process *)0 ||
      destination == (struct process *)0 ||
      source == destination ||
      process_current() != source) {
    return MINIRV_EINVAL;
  }

  spinlock_acquire(&source->lock);
  if (source->state != PROCESS_RUNNING ||
      source->address_space ==
          (struct address_space *)0 ||
      source->user_trap_ready != 1 ||
      source->user_trap_frame_page == (void *)0 ||
      source->scheduler_context_ready == 0) {
    spinlock_release(&source->lock);
    return MINIRV_EBUSY;
  }
  source_space = source->address_space;
  source_frame = (struct user_trap_frame *)
      source->user_trap_frame_page;
  spinlock_release(&source->lock);

  if (source_frame->magic !=
          MINIRV_TRAP_FRAME_MAGIC_VALUE ||
      source_frame->user_satp !=
          address_space_satp(source_space) ||
      source_frame->syscall.address_space !=
          source_space) {
    return MINIRV_EFAULT;
  }

  spinlock_acquire(&destination->lock);
  if (destination->state != PROCESS_EMBRYO ||
      destination->address_space ==
          (struct address_space *)0 ||
      destination->kernel_stack == (void *)0 ||
      destination->kernel_stack_top == 0 ||
      destination->running_hart !=
          MINIRV_PROCESS_NO_HART ||
      destination->scheduler_context_ready != 0 ||
      destination->user_trap_ready != 0 ||
      destination->user_trap_frame_page != (void *)0) {
    spinlock_release(&destination->lock);
    return MINIRV_EBUSY;
  }

  destination_space = destination->address_space;
  if (source_frame->user_program_counter >=
          VM_USER_ADDRESS_LIMIT ||
      (source_frame->user_program_counter & 1ULL) != 0 ||
      source_frame->sp == 0 ||
      source_frame->sp > VM_USER_ADDRESS_LIMIT ||
      (source_frame->sp & 0xFULL) != 0 ||
      address_space_query(
          destination_space,
          source_frame->user_program_counter,
          &physical_address,
          &permissions) != MINIRV_OK ||
      permissions_include(
          permissions,
          VM_PAGE_USER | VM_PAGE_EXECUTE) == 0 ||
      address_space_query(
          destination_space,
          source_frame->sp - 1ULL,
          &physical_address,
          &permissions) != MINIRV_OK ||
      permissions_include(
          permissions,
          VM_PAGE_USER | VM_PAGE_READ | VM_PAGE_WRITE) == 0) {
    spinlock_release(&destination->lock);
    return MINIRV_EFAULT;
  }

  destination_frame =
      (struct user_trap_frame *)page_alloc();
  if (destination_frame ==
      (struct user_trap_frame *)0) {
    spinlock_release(&destination->lock);
    return MINIRV_ENOMEM;
  }

  clone_user_trap_frame(
      destination_frame,
      source_frame,
      destination_space);
  result = address_space_map_page(
      destination_space,
      VM_TRAMPOLINE_ADDRESS,
      (paddr_t)(vaddr_t)__trampoline_start,
      VM_PAGE_READ | VM_PAGE_EXECUTE,
      0);
  if (result != MINIRV_OK) {
    page_free(destination_frame);
    spinlock_release(&destination->lock);
    return result;
  }

  result = address_space_map_page(
      destination_space,
      VM_TRAP_FRAME_ADDRESS,
      (paddr_t)(vaddr_t)destination_frame,
      VM_PAGE_READ | VM_PAGE_WRITE,
      0);
  if (result != MINIRV_OK) {
    (void)address_space_unmap_page(
        destination_space, VM_TRAMPOLINE_ADDRESS);
    page_free(destination_frame);
    spinlock_release(&destination->lock);
    return result;
  }

  destination->user_trap_frame_page =
      destination_frame;
  destination->user_trap_ready = 1;
  riscv_memory_fence();
  spinlock_release(&destination->lock);
  return MINIRV_OK;
}

static void reset_exec_user_registers(
    struct user_trap_frame *frame,
    vaddr_t entry_address,
    vaddr_t stack_pointer,
    vaddr_t argument_vector)
{
  frame->kernel_satp = 0;
  frame->kernel_stack_pointer = 0;
  frame->kernel_trap_handler = 0;
  frame->kernel_hart_id = MINIRV_PROCESS_NO_HART;
  frame->user_program_counter = entry_address;
  frame->ra = 0;
  frame->sp = stack_pointer;
  frame->gp = 0;
  frame->tp = 0;
  frame->t0 = 0;
  frame->t1 = 0;
  frame->t2 = 0;
  frame->s0 = 0;
  frame->s1 = 0;
  frame->a0 = 0;
  frame->a1 = argument_vector;
  frame->a2 = 0;
  frame->a3 = 0;
  frame->a4 = 0;
  frame->a5 = 0;
  frame->a6 = 0;
  frame->a7 = 0;
  frame->s2 = 0;
  frame->s3 = 0;
  frame->s4 = 0;
  frame->s5 = 0;
  frame->s6 = 0;
  frame->s7 = 0;
  frame->s8 = 0;
  frame->s9 = 0;
  frame->s10 = 0;
  frame->s11 = 0;
  frame->t3 = 0;
  frame->t4 = 0;
  frame->t5 = 0;
  frame->t6 = 0;
  frame->kernel_global_pointer = 0;
  frame->magic = MINIRV_TRAP_FRAME_MAGIC_VALUE;
}

i32 trap_prepare_current_process(
    struct process *process,
    struct address_space *new_space,
    vaddr_t entry_address,
    vaddr_t stack_pointer,
    u32 argument_count,
    vaddr_t argument_vector,
    struct address_space **replaced_space)
{
  struct user_trap_frame *frame;
  struct address_space *old_space;
  paddr_t physical_address;
  u64 permissions;
  i32 result;

  if (trap_user_initialized == 0 ||
      process == (struct process *)0 ||
      new_space == (struct address_space *)0 ||
      replaced_space == (struct address_space **)0 ||
      process_current() != process ||
      argument_count > MINIRV_USER_MAX_ARGUMENTS ||
      entry_address >= VM_USER_ADDRESS_LIMIT ||
      (entry_address & 1ULL) != 0 ||
      stack_pointer == 0 ||
      stack_pointer >= VM_USER_ADDRESS_LIMIT ||
      (stack_pointer &
       (MINIRV_USER_STACK_ALIGNMENT - 1ULL)) != 0 ||
      argument_vector != stack_pointer ||
      (argument_vector & (sizeof(vaddr_t) - 1ULL)) != 0) {
    return MINIRV_EINVAL;
  }
  *replaced_space = (struct address_space *)0;

  if (address_space_query(
          new_space,
          entry_address,
          &physical_address,
          &permissions) != MINIRV_OK ||
      permissions_include(
          permissions,
          VM_PAGE_USER | VM_PAGE_EXECUTE) == 0 ||
      address_space_query(
          new_space,
          stack_pointer,
          &physical_address,
          &permissions) != MINIRV_OK ||
      permissions_include(
          permissions,
          VM_PAGE_USER | VM_PAGE_READ | VM_PAGE_WRITE) == 0) {
    return MINIRV_EFAULT;
  }

  spinlock_acquire(&process->lock);
  if (process->state != PROCESS_RUNNING ||
      process->running_hart != trap_current_cpu_id() ||
      process->address_space ==
          (struct address_space *)0 ||
      process->address_space == new_space ||
      process->scheduler_context_ready != 1 ||
      process->user_trap_ready != 0 ||
      process->user_trap_frame_page != (void *)0) {
    spinlock_release(&process->lock);
    return MINIRV_EBUSY;
  }
  old_space = process->address_space;
  spinlock_release(&process->lock);

  frame = (struct user_trap_frame *)page_alloc();
  if (frame == (struct user_trap_frame *)0) {
    return MINIRV_ENOMEM;
  }
  clear_page(frame);

  result = address_space_map_page(
      new_space,
      VM_TRAMPOLINE_ADDRESS,
      (paddr_t)(vaddr_t)__trampoline_start,
      VM_PAGE_READ | VM_PAGE_EXECUTE,
      0);
  if (result != MINIRV_OK) {
    page_free(frame);
    return result;
  }

  result = address_space_map_page(
      new_space,
      VM_TRAP_FRAME_ADDRESS,
      (paddr_t)(vaddr_t)frame,
      VM_PAGE_READ | VM_PAGE_WRITE,
      0);
  if (result != MINIRV_OK) {
    (void)address_space_unmap_page(
        new_space, VM_TRAMPOLINE_ADDRESS);
    page_free(frame);
    return result;
  }

  reset_exec_user_registers(
      frame,
      entry_address,
      stack_pointer,
      argument_vector);
  frame->a0 = argument_count;
  frame->user_satp = address_space_satp(new_space);
  frame->syscall.address_space = new_space;
  frame->syscall.attached_hart =
      MINIRV_SYSCALL_NO_HART;

  spinlock_acquire(&process->lock);
  if (process->state != PROCESS_RUNNING ||
      process->running_hart != trap_current_cpu_id() ||
      process->address_space != old_space ||
      process->scheduler_context_ready != 1 ||
      process->user_trap_ready != 0 ||
      process->user_trap_frame_page != (void *)0) {
    spinlock_release(&process->lock);
    (void)address_space_unmap_page(
        new_space, VM_TRAP_FRAME_ADDRESS);
    (void)address_space_unmap_page(
        new_space, VM_TRAMPOLINE_ADDRESS);
    page_free(frame);
    return MINIRV_EBUSY;
  }

  process->address_space = new_space;
  process->user_trap_frame_page = frame;
  process->user_trap_ready = 1;
  riscv_memory_fence();
  spinlock_release(&process->lock);

  *replaced_space = old_space;
  return MINIRV_OK;
}

i32 trap_exec_process(
    struct process *process,
    struct address_space *new_space,
    vaddr_t entry_address,
    vaddr_t stack_pointer,
    u32 argument_count,
    vaddr_t argument_vector,
    struct address_space **replaced_space)
{
  struct user_trap_frame *frame;
  struct address_space *old_space;
  paddr_t physical_address;
  u64 permissions;
  i32 result;

  if (trap_user_initialized == 0 ||
      process == (struct process *)0 ||
      new_space == (struct address_space *)0 ||
      replaced_space == (struct address_space **)0 ||
      process_current() != process ||
      argument_count > MINIRV_USER_MAX_ARGUMENTS ||
      entry_address >= VM_USER_ADDRESS_LIMIT ||
      (entry_address & 1ULL) != 0 ||
      stack_pointer == 0 ||
      stack_pointer > VM_USER_ADDRESS_LIMIT ||
      (stack_pointer & 0xFULL) != 0 ||
      argument_vector < stack_pointer ||
      argument_vector >= VM_USER_ADDRESS_LIMIT ||
      (argument_vector & (sizeof(vaddr_t) - 1ULL)) != 0) {
    return MINIRV_EINVAL;
  }
  *replaced_space = (struct address_space *)0;

  if (address_space_query(
          new_space,
          entry_address,
          &physical_address,
          &permissions) != MINIRV_OK ||
      permissions_include(
          permissions,
          VM_PAGE_USER | VM_PAGE_EXECUTE) == 0 ||
      address_space_query(
          new_space,
          stack_pointer,
          &physical_address,
          &permissions) != MINIRV_OK ||
      permissions_include(
          permissions,
          VM_PAGE_USER | VM_PAGE_READ | VM_PAGE_WRITE) == 0) {
    return MINIRV_EFAULT;
  }

  spinlock_acquire(&process->lock);
  if (process->state != PROCESS_RUNNING ||
      process->address_space ==
          (struct address_space *)0 ||
      process->address_space == new_space ||
      process->user_trap_ready != 1 ||
      process->user_trap_frame_page == (void *)0 ||
      process->scheduler_context_ready == 0) {
    spinlock_release(&process->lock);
    return MINIRV_EBUSY;
  }
  old_space = process->address_space;
  frame = (struct user_trap_frame *)
      process->user_trap_frame_page;
  if (frame->magic != MINIRV_TRAP_FRAME_MAGIC_VALUE ||
      frame->user_satp != address_space_satp(old_space) ||
      frame->syscall.address_space != old_space ||
      frame->syscall.active == 0 ||
      frame->syscall.dispatching == 0 ||
      frame->syscall.attached_hart !=
          trap_current_cpu_id()) {
    spinlock_release(&process->lock);
    return MINIRV_EBUSY;
  }
  spinlock_release(&process->lock);

  result = address_space_map_page(
      new_space,
      VM_TRAMPOLINE_ADDRESS,
      (paddr_t)(vaddr_t)__trampoline_start,
      VM_PAGE_READ | VM_PAGE_EXECUTE,
      0);
  if (result != MINIRV_OK) {
    return result;
  }

  result = address_space_map_page(
      new_space,
      VM_TRAP_FRAME_ADDRESS,
      (paddr_t)(vaddr_t)frame,
      VM_PAGE_READ | VM_PAGE_WRITE,
      0);
  if (result != MINIRV_OK) {
    (void)address_space_unmap_page(
        new_space, VM_TRAMPOLINE_ADDRESS);
    return result;
  }

  spinlock_acquire(&process->lock);
  if (process->state != PROCESS_RUNNING ||
      process->address_space != old_space ||
      process->user_trap_frame_page != frame ||
      frame->syscall.address_space != old_space ||
      frame->syscall.active == 0 ||
      frame->syscall.dispatching == 0 ||
      frame->syscall.attached_hart !=
          trap_current_cpu_id()) {
    spinlock_release(&process->lock);
    (void)address_space_unmap_page(
        new_space, VM_TRAP_FRAME_ADDRESS);
    (void)address_space_unmap_page(
        new_space, VM_TRAMPOLINE_ADDRESS);
    return MINIRV_EBUSY;
  }

  reset_exec_user_registers(
      frame,
      entry_address,
      stack_pointer,
      argument_vector);
  frame->user_satp = address_space_satp(new_space);
  frame->syscall.address_space = new_space;
  process->address_space = new_space;
  riscv_memory_fence();
  spinlock_release(&process->lock);

  *replaced_space = old_space;
  return MINIRV_OK;
}

__attribute__((noreturn))
void trap_enter_user_process(void *argument)
{
  if (argument != (void *)0) {
    trap_fail_stop();
  }

  trap_return_to_user();
  trap_fail_stop();
}

static struct user_trap_frame *current_user_trap_frame(
    struct process **process_result)
{
  struct process *process = process_current();
  struct user_trap_frame *frame;

  if (process == (struct process *)0) {
    trap_fail_stop();
  }

  spinlock_acquire(&process->lock);
  if (process->state != PROCESS_RUNNING ||
      process->running_hart != trap_current_cpu_id() ||
      process->address_space ==
          (struct address_space *)0 ||
      process->user_trap_ready != 1 ||
      process->user_trap_frame_page == (void *)0) {
    trap_fail_stop();
  }

  frame = (struct user_trap_frame *)
      process->user_trap_frame_page;
  spinlock_release(&process->lock);

  if (frame->magic != MINIRV_TRAP_FRAME_MAGIC_VALUE) {
    trap_fail_stop();
  }

  if (process_result != (struct process **)0) {
    *process_result = process;
  }

  return frame;
}

static void validate_user_return_state(
    struct process *process,
    struct user_trap_frame *frame)
{
  paddr_t physical_address;
  u64 permissions;

  if (frame->user_satp !=
          address_space_satp(process->address_space) ||
      frame->user_program_counter >=
          VM_USER_ADDRESS_LIMIT ||
      (frame->user_program_counter & 1ULL) != 0 ||
      frame->sp == 0 ||
      frame->sp > VM_USER_ADDRESS_LIMIT ||
      (frame->sp & 0xFULL) != 0 ||
      frame->syscall.active != 0 ||
      frame->syscall.dispatching != 0 ||
      frame->syscall.attached_hart !=
          MINIRV_SYSCALL_NO_HART ||
      address_space_query(
          process->address_space,
          frame->user_program_counter,
          &physical_address,
          &permissions) != MINIRV_OK ||
      permissions_include(
          permissions,
          VM_PAGE_USER | VM_PAGE_EXECUTE) == 0 ||
      address_space_query(
          process->address_space,
          frame->sp - 1ULL,
          &physical_address,
          &permissions) != MINIRV_OK ||
      permissions_include(
          permissions,
          VM_PAGE_USER | VM_PAGE_READ | VM_PAGE_WRITE) == 0 ||
      address_space_query(
          process->address_space,
          VM_TRAMPOLINE_ADDRESS,
          &physical_address,
          &permissions) != MINIRV_OK ||
      physical_address !=
          (paddr_t)(vaddr_t)__trampoline_start ||
      permissions != (VM_PAGE_READ | VM_PAGE_EXECUTE) ||
      address_space_query(
          process->address_space,
          VM_TRAP_FRAME_ADDRESS,
          &physical_address,
          &permissions) != MINIRV_OK ||
      physical_address !=
          (paddr_t)(vaddr_t)frame ||
      permissions != (VM_PAGE_READ | VM_PAGE_WRITE)) {
    trap_fail_stop();
  }
}

TRAP_USER_PUBLIC
__attribute__((noreturn))
void trap_return_to_user(void)
{
  struct process *process;
  struct user_trap_frame *frame;
  user_trap_return_function_t return_function;
  u64 status;

  if (trap_user_initialized == 0 ||
      spinlock_held_count() != 0 ||
      interrupt_disable_depth() != 0) {
    trap_fail_stop();
  }

  if (process_current_killed() != 0) {
    process_exit(MINIRV_PROCESS_KILLED_STATUS);
  }

  (void)riscv_interrupt_disable();
  if (riscv_read_satp() != vm_kernel_satp()) {
    trap_fail_stop();
  }

  frame = current_user_trap_frame(&process);
  validate_user_return_state(process, frame);

  frame->kernel_satp = vm_kernel_satp();
  frame->kernel_stack_pointer = process->kernel_stack_top;
  frame->kernel_trap_handler =
      (vaddr_t)trap_handle_user;
  frame->kernel_hart_id = trap_current_cpu_id();
  frame->kernel_global_pointer =
      riscv_read_global_pointer();

  riscv_write_stvec(
      trampoline_alias((vaddr_t)user_trap_vector));
  riscv_write_sepc(frame->user_program_counter);
  status = riscv_read_sstatus();
  status &= ~(RISCV_SSTATUS_SPP | RISCV_SSTATUS_SIE);
  status |= RISCV_SSTATUS_SPIE;
  riscv_write_sstatus(status);

  return_function = (user_trap_return_function_t)
      trampoline_alias((vaddr_t)user_trap_return_asm);
  riscv_memory_fence();
  return_function(VM_TRAP_FRAME_ADDRESS,
                  frame->user_satp);
  trap_fail_stop();
}

static void dispatch_user_syscall(
    struct user_trap_frame *frame,
    struct address_space *space)
{
  struct syscall_context *context = &frame->syscall;

  if (context->active != 0 ||
      frame->user_program_counter >
          VM_USER_ADDRESS_LIMIT - 4ULL) {
    trap_fail_stop();
  }

  frame->user_program_counter += 4ULL;
  context->arguments[0] = frame->a0;
  context->arguments[1] = frame->a1;
  context->arguments[2] = frame->a2;
  context->arguments[3] = frame->a3;
  context->arguments[4] = frame->a4;
  context->arguments[5] = frame->a5;
  context->syscall_id = frame->a7;
  context->address_space = space;

  syscall_context_begin(context);
  riscv_interrupt_enable();
  syscall_dispatch();
  (void)riscv_interrupt_disable();
  frame->a0 = (u64)context->return_value;
  syscall_context_end();
}

TRAP_USER_PUBLIC
__attribute__((noreturn))
void trap_handle_user(void)
{
  const struct trap_record *record;
  struct process *process;
  struct user_trap_frame *frame;

  riscv_write_stvec((vaddr_t)kernel_trap_vector);
  record = trap_capture_current();
  if ((record->status & RISCV_SSTATUS_SPP) != 0 ||
      riscv_read_satp() != vm_kernel_satp()) {
    trap_fail_stop();
  }

  frame = current_user_trap_frame(&process);
  frame->user_program_counter = record->exception_pc;

  if (record->cause == RISCV_SCAUSE_USER_ECALL) {
    dispatch_user_syscall(frame, process->address_space);
  } else if (record->cause ==
             (RISCV_SCAUSE_INTERRUPT |
              RISCV_SCAUSE_SUPERVISOR_SOFTWARE)) {
    interrupt_handle_timer();
    scheduler_preempt_current();
  } else if (trap_dispatch_supervisor_interrupt(
                 record->cause) == 0) {
    trap_fail_stop();
  }

  trap_return_to_user();
}
