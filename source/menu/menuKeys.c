#include "menuKeys.h"

#define REG_KEYINPUT            (*(vu16*)0x04000130)

// Holding a direction key repeats it after REPEAT_DELAY frames, then every REPEAT_RATE frames.
#define REPEAT_DELAY            20
#define REPEAT_RATE             4

/// @brief Frames until the direction that is held repeats, or 0 if it does not.
static u32 sRepeatTimer;

u32 menuKeys_read(void)
{
    return ~REG_KEYINPUT & KEY_MASK;
}

u32 menuKeys_repeatDirections(u32 keys, u32 pressed)
{
    if (pressed & KEY_DIRECTIONS)
    {
        sRepeatTimer = REPEAT_DELAY;
        return pressed & KEY_DIRECTIONS;
    }
    u32 held = keys & KEY_DIRECTIONS;
    if (held == 0 || sRepeatTimer == 0 || --sRepeatTimer != 0)
        return 0;
    sRepeatTimer = REPEAT_RATE;
    return held;
}
