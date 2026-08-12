#include "exec_internal.h"
#include "process_internal.h"
#include "../../include/api/core/process.h"
#include "../../include/api/core/syscall.h"
#include "../../include/base/error.h"
#include "../../../user/include/syscall_ids.h"

static volatile u32 process_syscalls_registered;

static i64 fork_handler(void)
{
  return process_fork();
}

static i64 exit_handler(void)
{
  i32 status;
  i32 result = syscall_get_i32(0, &status);

  if (result != MINIRV_OK) {
    return result;
  }

  process_exit(status);
  return MINIRV_EFAULT;
}

static i64 wait_handler(void)
{
  vaddr_t status_address;
  i32 result = syscall_get_address(0, &status_address);

  if (result != MINIRV_OK) {
    return result;
  }

  return process_wait(status_address);
}

static i64 exec_handler(void)
{
  return process_exec_syscall();
}

static i64 kill_handler(void)
{
  i32 target_id;
  i32 result = syscall_get_i32(0, &target_id);

  if (result != MINIRV_OK) {
    return result;
  }
  return process_kill(target_id);
}

i32 process_syscalls_register(void)
{
  i32 result;

  if (process_syscalls_registered != 0) {
    return MINIRV_EEXIST;
  }

  result = syscall_register(
      MINIRV_SYS_FORK, fork_handler);
  if (result != MINIRV_OK) {
    return result;
  }

  result = syscall_register(
      MINIRV_SYS_EXIT, exit_handler);
  if (result != MINIRV_OK) {
    return result;
  }

  result = syscall_register(
      MINIRV_SYS_WAIT, wait_handler);
  if (result != MINIRV_OK) {
    return result;
  }

  result = syscall_register(
      MINIRV_SYS_EXEC, exec_handler);
  if (result != MINIRV_OK) {
    return result;
  }

  result = syscall_register(
      MINIRV_SYS_KILL, kill_handler);
  if (result != MINIRV_OK) {
    return result;
  }

  process_syscalls_registered = 1;
  return MINIRV_OK;
}
