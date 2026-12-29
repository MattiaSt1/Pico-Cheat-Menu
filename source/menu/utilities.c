#include "utilities.h"

void* memset(void* dst, int value, size_t count)
{
    u8* d = (u8*)dst;
    while (count--)
        *d++ = (u8)value;
    return dst;
}

void* memcpy(void* dst, const void* src, size_t count)
{
    u8* d = (u8*)dst;
    const u8* s = (const u8*)src;
    while (count--)
        *d++ = *s++;
    return dst;
}

u32 stringLength(const char* string)
{
    u32 length = 0;
    while (string[length] != 0)
        length++;
    return length;
}

u32 divide(u32 numerator, u32 denominator)
{
    u32 quotient = 0;
    for (int bit = 31; bit >= 0; bit--)
    {
        if ((numerator >> bit) >= denominator)
        {
            numerator -= denominator << bit;
            quotient |= 1u << bit;
        }
    }
    return quotient;
}

void setSharedWord(vu32* word, u32 value)
{
    *word = value;
    cheatmenu_cleanDataCache((const void*)word, sizeof(*word));
}

void waitVBlank(void)
{
    while (REG_VCOUNT == 192);
    while (REG_VCOUNT != 192);
}
