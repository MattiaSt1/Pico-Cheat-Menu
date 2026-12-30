#include "menuArm7.h"
#include "arm7Reader.h"
#include "menuState.h"

#define KEYXY_X_UP              (1 << 0)

arm7_report_t gArm7Report;

static bool sRunning;
static bool sXHeld;
static bool sXWasReleased;

static vu32* getArm7Call(void)
{
    return &gResident->list->arm7Call[2];
}

void menuArm7_update(void)
{
    if (!sRunning)
    {
        sRunning = true;
        setSharedWord(&gArm7Report.time, 0);
        setSharedWord(&gArm7Report.keys, 0);
        // The jump comes last, since the marker cheat may run at any time.
        vu32* call = getArm7Call();
        setSharedWord(&call[1], (u32)arm7Reader_run);
        setSharedWord(&call[0], CHEAT_MENU_ARM7_CALL_JUMP);
        return;
    }
    cheatmenu_invalidateDataCache(&gArm7Report, sizeof(gArm7Report));
    const u32 keys = gArm7Report.keys;
    if (keys == 0)
        return;
    const bool held = !((keys - 1) & KEYXY_X_UP);
    sXWasReleased |= !held;
    sXHeld = held && sXWasReleased;
}

void menuArm7_stop(void)
{
    if (!sRunning)
        return;
    setSharedWord(getArm7Call(), CHEAT_MENU_ARM7_CALL_RETURN);
    sRunning = false;
    sXHeld = false;
    // The ARM7 may have taken the jump right before. Then it needs less than a millisecond for the code, which runs
    // with the interrupts off. A whole frame is enough in any case, and also passes if the ARM7 is stuck.
    waitVBlank();
    waitVBlank();
}

bool menuArm7_isXHeld(void)
{
    return sXHeld;
}

u32 menuArm7_getTime(void)
{
    return gArm7Report.time;
}

void menuArm7_requestTime(void)
{
    setSharedWord(&gArm7Report.time, 0);
}
