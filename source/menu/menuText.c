#include "menuText.h"

static const u32 sPowersOfTen[MAX_DIGITS] =
{
    1000000000, 100000000, 10000000, 1000000, 100000, 10000, 1000, 100, 10, 1
};

u32 menuText_takeDigit(u32* value, u32 place)
{
    u32 digit = 0;
    while (*value >= sPowersOfTen[place])
    {
        *value -= sPowersOfTen[place];
        digit++;
    }
    return digit;
}

u32 menuText_formatNumber(char* dst, u32 value)
{
    u32 length = 0;
    for (u32 i = 0; i < MAX_DIGITS; i++)
    {
        u32 digit = menuText_takeDigit(&value, i);
        if (digit != 0 || length != 0 || i == MAX_DIGITS - 1)
            dst[length++] = '0' + digit;
    }
    dst[length] = 0;
    return length;
}

u32 menuText_formatPosition(char* dst, u32 number, u32 count)
{
    u32 length = menuText_formatNumber(dst, number);
    dst[length++] = '/';
    return length + menuText_formatNumber(&dst[length], count);
}

const char* menuText_getSizeName(u32 size)
{
    switch (size)
    {
        case 1:     return "1 byte";
        case 2:     return "2 bytes";
        default:    return "4 bytes";
    }
}

void menuText_formatHex(char* dst, u32 value)
{
    for (u32 i = 0; i < 8; i++)
    {
        u32 digit = (value >> (28 - i * 4)) & 0xF;
        dst[i] = digit < 10 ? '0' + digit : 'A' + digit - 10;
    }
    dst[8] = 0;
}
