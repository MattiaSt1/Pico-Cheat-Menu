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
    bool saved = false;
    if (box->installCheatMenu && cheatMenuHotkey_isValid(hotkey))
    {
        // The file is overwritten in place and only then cut to size, so that a failed write leaves the previous
        // combination in the file instead of an empty file.
        FIL file;
        if (f_open(&file, PARASITE_HOTKEY_PATH, FA_OPEN_ALWAYS | FA_WRITE) == FR_OK)
        {
            UINT written;
            saved = f_write(&file, &hotkey, sizeof(hotkey), &written) == FR_OK && written == sizeof(hotkey) &&
                f_truncate(&file) == FR_OK && f_sync(&file) == FR_OK;
            if (f_close(&file) != FR_OK)
                saved = false;
        }
    }
    if (saved)
    {
        auto resident = (cheat_menu_resident_t*)((u8*)box->cheatList + box->cheatList->marker[5]);
        resident->hotkey = hotkey;
        box->hotkey = hotkey;
    }
    box->hotkeyStatus = saved ? PARASITE_HOTKEY_SAVED : PARASITE_HOTKEY_FAILED;
}
