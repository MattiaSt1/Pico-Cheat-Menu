// Touch hook: reads the touch screen for the in-game menu, which runs on the arm9 and cannot read it.
//
// The arm7 of the game keeps running while the menu is open, and its vblank interrupt runs the cheat engine, which runs
// the hook.

#include "touchReader.h"

void touchHook_update(touch_hook_t* hook)
{
    // The interrupt may have come in the middle of a transfer of the game, which must not be disturbed. The state then
    // stays as it is until the next frame.
    u32 control = REG_SPICNT;
    if (control & (SPICNT_BUSY | SPICNT_HOLD_CS))
        return;
    hook->state = touch_read(&hook->calibration, hook->dsiMode, hook->state);
    REG_SPICNT = control;
}
