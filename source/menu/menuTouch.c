#include "menuTouch.h"

static touch_hook_t* sHook;
static touch_input_t sInput;

static void setMode(u32 mode)
{
    sHook->mode = mode;
    // The arm7 does not see the data cache of the arm9.
    cheatmenu_cleanDataCache((const void*)&sHook->mode, sizeof(sHook->mode));
}

void menuTouch_start(cheat_menu_resident_t* resident)
{
    sHook = (touch_hook_t*)((u8*)resident + resident->touchHookOffset);
    setMode(resident->dsiMode ? TOUCH_HOOK_DSI_MODE : TOUCH_HOOK_DS_MODE);
}

void menuTouch_stop(void)
{
    setMode(TOUCH_HOOK_OFF);
}

const touch_input_t* menuTouch_update(void)
{
    // The cache line may also hold data of the DLDI driver, so it is written back before it is discarded.
    const void* state = (const void*)&sHook->state;
    cheatmenu_cleanDataCache(state, sizeof(sHook->state));
    cheatmenu_invalidateDataCache(state, sizeof(sHook->state));
    touch_updateInput(&sInput, sHook->state);
    return &sInput;
}
