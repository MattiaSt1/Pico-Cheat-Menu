#include "common.h"
#include "ParasiteDefinitions.h"
#include "FileHelpers.h"
#include "HotkeySettings.h"

u32 hotkeySettings_load()
{
    FIL file;
    if (f_open(&file, PARASITE_HOTKEY_PATH, FA_READ) != FR_OK)
        return CHEAT_MENU_DEFAULT_HOTKEY;
    u32 hotkey;
    bool valid = f_size(&file) == sizeof(hotkey) && file_readAt(&file, 0, &hotkey, sizeof(hotkey)) &&
        cheatMenuHotkey_isValid(hotkey);
    f_close(&file);
    return valid ? hotkey : CHEAT_MENU_DEFAULT_HOTKEY;
}

void hotkeySettings_save(parasite_mailbox_t* box)
{
    u32 hotkey = box->requestedHotkey;
    bool saved = box->installCheatMenu && cheatMenuHotkey_isValid(hotkey) &&
        file_replace(PARASITE_HOTKEY_PATH, &hotkey, sizeof(hotkey));
    if (saved)
    {
        auto resident = (cheat_menu_resident_t*)((u8*)box->cheatList + box->cheatList->marker[5]);
        resident->hotkey = hotkey;
        box->hotkey = hotkey;
    }
    box->hotkeyStatus = saved ? PARASITE_SAVE_DONE : PARASITE_SAVE_FAILED;
}
