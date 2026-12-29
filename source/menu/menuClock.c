#include "menuClock.h"
#include "clockReader.h"
#include "menuState.h"

// Frames until the ARM7 is asked again.
#define CLOCK_FRAMES            600

clock_answer_t gClockAnswer;

static u32 sTime; // see CLOCK_TIME
static bool sAsked;
static u32 sWaitFrames;

static vu32* getArm7Call(void)
{
    return &gResident->list->arm7Call[2];
}

void menuClock_update(void)
{
    vu32* call = getArm7Call();
    if (sAsked)
    {
        cheatmenu_invalidateDataCache(&gClockAnswer, sizeof(gClockAnswer));
        u32 answer = gClockAnswer.answer;
        if (answer == 0)
            return;
        setSharedWord(&call[0], CHEAT_MENU_ARM7_CALL_RETURN);
        sAsked = false;
        sTime = answer & ~CLOCK_ANSWERED;
        sWaitFrames = CLOCK_FRAMES;
        return;
    }
    if (sWaitFrames != 0)
    {
        sWaitFrames--;
        return;
    }
    sAsked = true;
    setSharedWord(&gClockAnswer.answer, 0);
    // The jump comes last, since the marker cheat may run at any time.
    setSharedWord(&call[1], (u32)clockReader_run);
    setSharedWord(&call[0], CHEAT_MENU_ARM7_CALL_JUMP);
}

void menuClock_stop(void)
{
    if (!sAsked)
        return;
    setSharedWord(getArm7Call(), CHEAT_MENU_ARM7_CALL_RETURN);
    sAsked = false;
    // The ARM7 may have taken the jump right before. Then it needs less than a millisecond for the code, which runs
    // with the interrupts off. A whole frame is enough in any case, and also passes if the ARM7 is stuck.
    waitVBlank();
    waitVBlank();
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
