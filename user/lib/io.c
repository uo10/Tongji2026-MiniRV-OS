#include "../include/runtime.h"

minirv_ssize_t minirv_write_all(
    int descriptor,
    const void *buffer,
    minirv_size_t length)
{
    const unsigned char *bytes;
    minirv_size_t completed;
    minirv_ssize_t written;

    bytes = (const unsigned char *)buffer;
    completed = 0UL;
    while (completed < length)
    {
        written = minirv_write(
            descriptor, bytes + completed, length - completed);
        if (written <= 0)
        {
            return completed != 0UL
                ? (minirv_ssize_t)completed
                : written;
        }
        completed += (minirv_size_t)written;
    }
    return (minirv_ssize_t)completed;
}

int minirv_puts(int descriptor, const char *text)
{
    minirv_size_t length;

    length = minirv_strlen(text);
    return minirv_write_all(descriptor, text, length) ==
            (minirv_ssize_t)length
        ? 0
        : -1;
}

int minirv_put_line(int descriptor, const char *text)
{
    if (minirv_puts(descriptor, text) < 0)
    {
        return -1;
    }
    return minirv_write_all(descriptor, "\n", 1UL) == 1 ? 0 : -1;
}

int minirv_put_integer(int descriptor, long value)
{
    char buffer[24];
    unsigned long magnitude;
    minirv_size_t start;
    minirv_size_t end;
    char temporary;

    start = 0UL;
    if (value < 0)
    {
        buffer[start++] = '-';
        magnitude = 0UL - (unsigned long)value;
    }
    else
    {
        magnitude = (unsigned long)value;
    }
    end = start;
    do
    {
        buffer[end++] = (char)('0' + magnitude % 10UL);
        magnitude /= 10UL;
    } while (magnitude != 0UL);

    for (magnitude = start; magnitude < (start + end) / 2UL; magnitude++)
    {
        temporary = buffer[magnitude];
        buffer[magnitude] = buffer[end - 1UL - (magnitude - start)];
        buffer[end - 1UL - (magnitude - start)] = temporary;
    }
    return minirv_write_all(descriptor, buffer, end) ==
            (minirv_ssize_t)end
        ? 0
        : -1;
}

const char *minirv_error_string(int error)
{
    switch (error)
    {
        case -1: return "invalid argument";
        case -2: return "out of memory";
        case -3: return "not found";
        case -4: return "I/O error";
        case -5: return "busy";
        case -6: return "bad user address";
        case -7: return "no space";
        case -8: return "already exists";
        case -9: return "not implemented";
        case -10: return "try again";
        case -11: return "bad file descriptor";
        case -12: return "process file table full";
        case -13: return "system file table full";
        case -14: return "not a directory";
        case -15: return "is a directory";
        case -16: return "directory not empty";
        case -17: return "broken pipe";
        case -18: return "access denied";
        case -19: return "name too long";
        default: return "unknown error";
    }
}
