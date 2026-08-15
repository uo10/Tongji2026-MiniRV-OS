#include "mock_usercopy.h"
#include <string.h>

int   mock_usercopy_mode    = 0;
int   mock_copy_to_user_mode = 0;
u8    mock_usercopy_buffer[256];
usize mock_usercopy_written  = 0;

void mock_usercopy_reset(void)
{
    mock_usercopy_mode    = 0;
    mock_copy_to_user_mode = 0;
    mock_usercopy_written = 0;
    memset(mock_usercopy_buffer, 0, sizeof(mock_usercopy_buffer));
}

/*
 * mock copy_from_user：从 user_source 复制数据到 kernel_destination。
 * 在 mock 模式下，user_source 被视为内核可读的指针。
 */
i32 copy_from_user(struct address_space *space,
                   void *kernel_destination,
                   vaddr_t user_source,
                   usize length)
{
    (void)space;
    if (mock_usercopy_mode < 0) {
        return mock_usercopy_mode;
    }
    memcpy(kernel_destination, (const void *)user_source, length);
    return 0;
}

/*
 * mock copy_to_user：从 kernel_source 复制数据到 user_destination。
 * 数据同时保存到 mock_usercopy_buffer 供测试验证。
 */
i32 copy_to_user(struct address_space *space,
                 vaddr_t user_destination,
                 const void *kernel_source,
                 usize length)
{
    (void)space;
    if (mock_usercopy_mode < 0) {
        return mock_usercopy_mode;
    }
    if (mock_copy_to_user_mode < 0) {
        return mock_copy_to_user_mode;
    }

    if (user_destination != 0) {
        memcpy((void *)user_destination, kernel_source, length);
    }

    if (mock_usercopy_written + length <= sizeof(mock_usercopy_buffer)) {
        memcpy(mock_usercopy_buffer + mock_usercopy_written,
               kernel_source, length);
        mock_usercopy_written += length;
    }

    return 0;
}
