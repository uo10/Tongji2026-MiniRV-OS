#include <string.h>

#include "../../../kernel/include/api/core/syscall.h"
#include "../../../kernel/include/base/constants.h"
#include "../../../kernel/include/base/error.h"
#include "mock_syscall.h"

#define MOCK_SYSCALL_ARGUMENT_COUNT 6

static syscall_handler_t mock_handlers[MINIRV_MAX_SYSCALLS];
static vaddr_t mock_arguments[MOCK_SYSCALL_ARGUMENT_COUNT];

i32 mock_syscall_registration_failure_id = -1;
i32 mock_syscall_registration_failure_status = MINIRV_EIO;

void mock_syscall_reset(void)
{
    memset(mock_handlers, 0, sizeof(mock_handlers));
    memset(mock_arguments, 0, sizeof(mock_arguments));
    mock_syscall_registration_failure_id = -1;
    mock_syscall_registration_failure_status = MINIRV_EIO;
}

void mock_syscall_set_i32(i32 index, i32 value)
{
    if (index >= 0 && index < MOCK_SYSCALL_ARGUMENT_COUNT)
    {
        mock_arguments[index] = (vaddr_t)(i64)value;
    }
}

void mock_syscall_set_address(i32 index, vaddr_t value)
{
    if (index >= 0 && index < MOCK_SYSCALL_ARGUMENT_COUNT)
    {
        mock_arguments[index] = value;
    }
}

i64 mock_syscall_invoke(u32 identifier)
{
    if (
        identifier >= MINIRV_MAX_SYSCALLS ||
        mock_handlers[identifier] == 0)
    {
        return MINIRV_ENOSYS;
    }
    return mock_handlers[identifier]();
}

i32 mock_syscall_is_registered(u32 identifier)
{
    return
        identifier < MINIRV_MAX_SYSCALLS &&
        mock_handlers[identifier] != 0;
}

i32 syscall_register(u32 identifier, syscall_handler_t handler)
{
    if ((i32)identifier == mock_syscall_registration_failure_id)
    {
        return mock_syscall_registration_failure_status;
    }
    if (identifier >= MINIRV_MAX_SYSCALLS || handler == 0)
    {
        return MINIRV_EINVAL;
    }
    mock_handlers[identifier] = handler;
    return MINIRV_OK;
}

i32 syscall_get_i32(i32 index, i32 *value)
{
    if (
        index < 0 || index >= MOCK_SYSCALL_ARGUMENT_COUNT ||
        value == 0)
    {
        return MINIRV_EINVAL;
    }
    *value = (i32)mock_arguments[index];
    return MINIRV_OK;
}

i32 syscall_get_address(i32 index, vaddr_t *value)
{
    if (
        index < 0 || index >= MOCK_SYSCALL_ARGUMENT_COUNT ||
        value == 0)
    {
        return MINIRV_EINVAL;
    }
    *value = mock_arguments[index];
    return MINIRV_OK;
}

i32 syscall_get_string(
    i32 index,
    char *buffer,
    usize maximum_length)
{
    const char *source;
    usize offset;

    if (
        index < 0 || index >= MOCK_SYSCALL_ARGUMENT_COUNT ||
        buffer == 0 || maximum_length == 0U)
    {
        return MINIRV_EINVAL;
    }
    source = (const char *)mock_arguments[index];
    if (source == 0)
    {
        return MINIRV_EFAULT;
    }
    for (offset = 0U; offset < maximum_length; offset++)
    {
        buffer[offset] = source[offset];
        if (buffer[offset] == '\0')
        {
            return MINIRV_OK;
        }
    }
    return MINIRV_ENAMETOOLONG;
}
