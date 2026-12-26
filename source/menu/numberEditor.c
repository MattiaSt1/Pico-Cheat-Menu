#include "numberEditor.h"
#include "cheatSearch.h"
#include "menuKeys.h"
#include "menuText.h"

// The digits from the most significant one on, and the selected one.
static bool sOpen;
static u8 sDigits[MAX_DIGITS];
static u32 sDigitCount;
static u32 sPosition;

void numberEditor_start(u32 value, u32 size)
{
    sOpen = true;
    sDigitCount = size == 1 ? 3 : (size == 2 ? 5 : MAX_DIGITS);
    sPosition = sDigitCount - 1;
    for (u32 i = 0; i < sDigitCount; i++)
        sDigits[i] = menuText_takeDigit(&value, MAX_DIGITS - sDigitCount + i);
}

void numberEditor_close(void)
{
    sOpen = false;
}

bool numberEditor_isOpen(void)
{
    return sOpen;
}

u32 numberEditor_getValue(u32 size)
{
    u32 max = cheatSearch_getMaxValue(size);
    u32 value = 0;
    for (u32 i = 0; i < sDigitCount; i++)
    {
        // Ten digits can exceed 32 bits.
        if (value > 429496729 || (value == 429496729 && sDigits[i] > 5))
            return max;
        value = value * 10 + sDigits[i];
    }
    return value > max ? max : value;
}

u32 numberEditor_handleKeys(u32 keys, u32 pressed)
{
    if (pressed & (KEY_A | KEY_B))
    {
        sOpen = false;
        return (pressed & KEY_A) ? NUMBER_EDITOR_CONFIRMED : NUMBER_EDITOR_CANCELLED;
    }
    u32 directions = menuKeys_repeatDirections(keys, pressed);
    u8* digit = &sDigits[sPosition];
    if ((directions & KEY_LEFT) && sPosition > 0)
        sPosition--;
    else if ((directions & KEY_RIGHT) && sPosition + 1 < sDigitCount)
        sPosition++;
    else if (directions & KEY_UP)
        *digit = *digit == 9 ? 0 : *digit + 1;
    else if (directions & KEY_DOWN)
        *digit = *digit == 0 ? 9 : *digit - 1;
    return NUMBER_EDITOR_CONTINUE;
}

u32 numberEditor_getWidth(void)
{
    return sDigitCount * DIGIT_WIDTH;
}

void numberEditor_put(text_row_t* row, u32 x)
{
    for (u32 i = 0; i < sDigitCount; i++)
    {
        char digit[2] = { '0' + sDigits[i], 0 };
        menuUi_putDigits(row, x + i * DIGIT_WIDTH, digit, DIGIT_WIDTH, i == sPosition ? COLOR_YELLOW : COLOR_WHITE);
    }
}

u32 numberEditor_touch(u32 x)
{
    u32 position = divide(x, DIGIT_WIDTH);
    if (position == sPosition)
        return KEY_UP;
    sPosition = position;
    return 0;
}
