#ifndef MINIRV_TEST_MOCK_SYSCALL_H
#define MINIRV_TEST_MOCK_SYSCALL_H

#include "../../../kernel/include/base/types.h"

void mock_syscall_reset(void);
void mock_syscall_set_i32(i32 index, i32 value);
void mock_syscall_set_address(i32 index, vaddr_t value);
i64 mock_syscall_invoke(u32 identifier);
i32 mock_syscall_is_registered(u32 identifier);

extern i32 mock_syscall_registration_failure_id;
extern i32 mock_syscall_registration_failure_status;

#endif
