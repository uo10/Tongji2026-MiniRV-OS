#include "../include/runtime.h"

minirv_size_t minirv_strlen(const char *text)
{
    minirv_size_t length;

    length = 0UL;
    while (text[length] != '\0')
    {
        length++;
    }
    return length;
}

int minirv_strcmp(const char *left, const char *right)
{
    minirv_size_t index;

    index = 0UL;
    while (left[index] != '\0' && left[index] == right[index])
    {
        index++;
    }
    return
        (int)(unsigned char)left[index] -
        (int)(unsigned char)right[index];
}

void *minirv_memset(void *destination, int value, minirv_size_t length)
{
    unsigned char *bytes;
    minirv_size_t index;

    bytes = (unsigned char *)destination;
    for (index = 0UL; index < length; index++)
    {
        bytes[index] = (unsigned char)value;
    }
    return destination;
}

void *minirv_memcpy(
    void *destination,
    const void *source,
    minirv_size_t length)
{
    unsigned char *destination_bytes;
    const unsigned char *source_bytes;
    minirv_size_t index;

    destination_bytes = (unsigned char *)destination;
    source_bytes = (const unsigned char *)source;
    for (index = 0UL; index < length; index++)
    {
        destination_bytes[index] = source_bytes[index];
    }
    return destination;
}
