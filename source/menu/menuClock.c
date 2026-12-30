#include "menuClock.h"
#include "arm7Reader.h"
#include "menuArm7.h"

// Frames until the ARM7 reads the time again.
#define CLOCK_FRAMES            600

static u32 sTime; // see CLOCK_TIME
static u32 sWaitFrames;

void menuClock_update(void)
{
    if (sWaitFrames != 0)
    {
        if (--sWaitFrames == 0)
            menuArm7_requestTime();
        return;
    }
    const u32 time = menuArm7_getTime();
    if (time == 0)
        return;
    sTime = time & ~ARM7_TIME_READ;
    sWaitFrames = CLOCK_FRAMES;
}

void menuClock_draw(text_row_t* row)
{
    if (sTime == CLOCK_TIME_UNKNOWN)
        return;
    clock_digits_t hour, minute;
    clock_formatTime(sTime, hour, minute);
    // The frame has the color of the card.
    menuUi_putDigits(row, CLOCK_X, hour, DIGIT_WIDTH, COLOR_WHITE);
    menuUi_putText(row, CLOCK_X + 2 * DIGIT_WIDTH, ":", SCREEN_WIDTH, COLOR_WHITE);
    menuUi_putDigits(row, CLOCK_X + 2 * DIGIT_WIDTH + CLOCK_COLON_WIDTH, minute, DIGIT_WIDTH, COLOR_WHITE);
    menuUi_putClockFrame(row);
}
