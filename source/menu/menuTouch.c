#include "menuTouch.h"

static vu32* sTouchCall;
static touch_hook_t* sHook;
static touch_input_t sInput;

/// @brief Sets a word that the arm7 reads. The arm7 does not see the data cache of the arm9.
static void setSharedWord(vu32* word, u32 value)
{
    *word = value;
    cheatmenu_cleanDataCache((const void*)word, sizeof(*word));
}

void menuTouch_start(cheat_menu_resident_t* resident, touch_hook_t* hook)
{
    sHook = hook;
    setSharedWord(&sHook->dsiMode, resident->dsiMode);
    // The jump comes last, since the marker cheat may run at any time.
    sTouchCall = &resident->list->touchCall[2];
    setSharedWord(&sTouchCall[1], (u32)sHook);
    setSharedWord(&sTouchCall[0], CHEAT_MENU_TOUCH_CALL_JUMP);
}

void menuTouch_stop(void)
{
    setSharedWord(&sTouchCall[0], CHEAT_MENU_TOUCH_CALL_RETURN);
}

const touch_input_t* menuTouch_update(void)
{
    cheatmenu_invalidateDataCache((const void*)&sHook->state, sizeof(sHook->state));
    touch_updateInput(&sInput, sHook->state);
    return &sInput;
}
