#include "../../include/api/core/process.h"
#include "../../include/api/core/sync.h"
#include "../../include/api/core/usercopy.h"
#include "../../include/api/io/console.h"
#include "../../include/base/constants.h"
#include "../../include/base/error.h"
#include "../../include/base/types.h"

#include "../uart/uart_internal.h"
#include "console_internal.h"

#define ASCII_BACKSPACE 0x08
#define ASCII_DELETE    0x7f

static struct console_state console;
static u8 console_read_channel;

static void console_echo_backspace(void)
{
    uart_put_char('\b');
    uart_put_char(' ');
    uart_put_char('\b');
}

void console_system_init(void)
{
    spinlock_init(&console.lock, "console");

    console.read_index = 0;
    console.write_index = 0;
    console.edit_index = 0;

    uart_enable_receive_interrupt();
}

void console_receive_char(i32 character)
{
    spinlock_acquire(&console.lock);

    if (character == '\r') {
        character = '\n';
    }

    if (character == ASCII_BACKSPACE ||
        character == ASCII_DELETE) {

        if (console.edit_index > console.write_index) {
            console.edit_index--;
            console_echo_backspace();
        }

        spinlock_release(&console.lock);
        return;
    }

    if (character == '\n') {
        if (console.edit_index - console.read_index <
            MINIRV_CONSOLE_INPUT_SIZE) {

            console.input[
                console.edit_index % MINIRV_CONSOLE_INPUT_SIZE
            ] = '\n';

            console.edit_index++;
            console.write_index = console.edit_index;

            uart_put_char('\n');

            /*
             * 注意锁顺序。
             * 根据 A 的 process_wakeup 实现决定是否允许持 console.lock 调用。
             * 当前接口文档写的是“允许，但不得形成反向等待”。
             */
            process_wakeup(&console_read_channel);
        }

        spinlock_release(&console.lock);
        return;
    }

    if (character >= 0x20 && character <= 0x7e) {
        if (console.edit_index - console.read_index <
            MINIRV_CONSOLE_INPUT_SIZE) {

            console.input[
                console.edit_index % MINIRV_CONSOLE_INPUT_SIZE
            ] = (u8)character;

            console.edit_index++;
            uart_put_char(character);
        } else {
            uart_put_char('\a');
        }
    }

    spinlock_release(&console.lock);
}

usize console_read_kernel(u8 *buf, usize len)
{
    usize n = 0;

    spinlock_acquire(&console.lock);

    while (n < len && console.read_index < console.write_index) {
        u8 ch = console.input[
            console.read_index % MINIRV_CONSOLE_INPUT_SIZE
        ];

        console.read_index++;
        buf[n] = ch;
        n++;

        if (ch == '\n') {
            break;
        }
    }

    spinlock_release(&console.lock);
    return n;
}

isize console_try_read_kernel(u8 *buffer, usize length)
{
    usize n = 0;

    if (length == 0) {
        return 0;
    }

    spinlock_acquire(&console.lock);

    if (console.read_index == console.write_index) {
        spinlock_release(&console.lock);
        return MINIRV_EAGAIN;
    }

    while (n < length && console.read_index < console.write_index) {
        u8 ch = console.input[
            console.read_index % MINIRV_CONSOLE_INPUT_SIZE
        ];

        console.read_index++;
        buffer[n] = ch;
        n++;

        if (ch == '\n') {
            break;
        }
    }

    spinlock_release(&console.lock);
    return (isize)n;
}

isize console_read_kernel_blocking(void *buffer, usize length)
{
    u8 *output;
    usize copied;

    if (buffer == 0 && length != 0U) {
        return MINIRV_EINVAL;
    }
    if (length == 0U) {
        return 0;
    }

    output = (u8 *)buffer;
    copied = 0U;
    spinlock_acquire(&console.lock);
    while (copied < length) {
        u8 character;

        while (console.read_index == console.write_index) {
            process_sleep(&console_read_channel, &console.lock);
        }
        character = console.input[
            console.read_index % MINIRV_CONSOLE_INPUT_SIZE
        ];
        console.read_index++;
        output[copied] = character;
        copied++;
        if (character == '\n') {
            break;
        }
    }
    spinlock_release(&console.lock);
    return (isize)copied;
}

isize console_write_kernel(const void *buffer, usize length)
{
    const u8 *input;
    usize index;

    if (buffer == 0 && length != 0U) {
        return MINIRV_EINVAL;
    }

    input = (const u8 *)buffer;
    for (index = 0U; index < length; index++) {
        uart_put_char(input[index]);
    }
    return (isize)length;
}

isize console_read(vaddr_t user_destination, usize length)
{
    struct address_space *space;
    usize copied = 0;

    if (length == 0) {
        return 0;
    }

    space = process_current_address_space();
    if (space == 0) {
        return MINIRV_EFAULT;
    }

    spinlock_acquire(&console.lock);

    while (copied < length) {
        u8 character;
        i32 result;

        while (console.read_index == console.write_index) {
            /*
             * process_sleep 必须以持有 console.lock 为前提。
             * 它内部原子地睡眠并释放锁，醒来后重新持有锁。
             */
            process_sleep(&console_read_channel, &console.lock);
        }

        character =
            console.input[
                console.read_index % MINIRV_CONSOLE_INPUT_SIZE
            ];

        /*
         * copy_to_user 不睡眠，根据接口可在短锁内调用。
         * 但长期更推荐先拷贝进小型内核缓冲，再一次性 copy。
         */
        result = copy_to_user(
            space,
            user_destination + copied,
            &character,
            1
        );

        if (result < 0) {
            spinlock_release(&console.lock);

            if (copied > 0) {
                return (isize)copied;
            }

            return result;
        }

        console.read_index++;
        copied++;

        if (character == '\n') {
            break;
        }
    }

    spinlock_release(&console.lock);
    return (isize)copied;
}

isize console_write(vaddr_t user_source, usize length)
{
    struct address_space *space;
    u8 buffer[64];
    usize written = 0;

    space = process_current_address_space();
    if (space == 0) {
        return MINIRV_EFAULT;
    }

    while (written < length) {
        usize chunk = length - written;
        i32 result;

        if (chunk > sizeof(buffer)) {
            chunk = sizeof(buffer);
        }

        result = copy_from_user(
            space,
            buffer,
            user_source + written,
            chunk
        );

        if (result < 0) {
            if (written > 0) {
                return (isize)written;
            }

            return result;
        }

        for (usize index = 0; index < chunk; index++) {
            uart_put_char(buffer[index]);
        }

        written += chunk;
    }

    return (isize)written;
}

#ifdef MINIRV_TEST
usize console_test_read_index(void)
{
    usize idx;
    spinlock_acquire(&console.lock);
    idx = console.read_index;
    spinlock_release(&console.lock);
    return idx;
}

usize console_test_write_index(void)
{
    usize idx;
    spinlock_acquire(&console.lock);
    idx = console.write_index;
    spinlock_release(&console.lock);
    return idx;
}

usize console_test_edit_index(void)
{
    usize idx;
    spinlock_acquire(&console.lock);
    idx = console.edit_index;
    spinlock_release(&console.lock);
    return idx;
}
#endif
