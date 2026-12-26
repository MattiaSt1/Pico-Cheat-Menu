// In-game cheat menu.
//
// The menu is a position-independent blob that the parasite stores in the cheat menu file, followed by the cheat menu
// data of the game (see CheatMenuDefinitions.h). When the button combination is pressed, the resident part loads the
// menu image into memory that holds the game's code and calls cheatmenu_entry (entry.s). The menu runs inside the
// interrupt handler of the game, so the game is paused while the menu is open. The image is loaded from the file each
// time, so all static variables start at zero.
//
// The parts of the menu:
//   - cheatListView, descriptionView and searchView are the screens;
//   - menuFrame draws the open screen, with its header, its footer and messages;
//   - touchControl turns what the pen does into buttons;
//   - cheatData reads the cheats from usrcheat.dat and knows which of them are on;
//   - activeCheats writes the enabled cheats to the cheat list;
//   - cheatSearch does the search, and searchFile keeps its state in the cheat search file;
//   - menuUi draws rows of text with sprites on the sub engine, with the tiles of menuTiles;
//   - softReset starts the game again or returns to Pico Launcher.
//
// While the menu is open, the resident part holds the SDK card lock, so that the menu can use the SD card. When the
// menu is closed after changes, the enabled cheats are written to the cheat list, and the enable bits and the position
// in the list are written back to the cheat menu file for the next time.

#include "activeCheats.h"
#include "cheatData.h"
#include "cheatListView.h"
#include "descriptionView.h"
#include "menuFrame.h"
#include "menuKeys.h"
#include "menuState.h"
#include "menuTouch.h"
#include "searchView.h"
#include "softReset.h"
#include "touchControl.h"

// Holding L for this many frames returns to Pico Launcher; releasing it earlier starts the game again. The hint appears
// once L is held longer than a normal press.
#define LAUNCHER_HOLD_FRAMES    120
#define LAUNCHER_HINT_FRAMES    20

/// @brief Called by cheatmenu_entry in entry.s with the number of cheats in the cheat list, including the marker.
///        Returns the new number.
u32 cheatmenu_main(cheat_menu_resident_t* resident, u32 numberOfCheats);

/// @brief See menuState.h.
cheat_menu_resident_t* gResident;
cheat_menu_data_t* gData;
u32 gScreen;
bool gCheatsChanged;

/// @brief Frames that L has been held, or 0 if it is not held or has already been handled.
static u32 sLeaveKeyFrames;

/// @brief Applies the changes, which can change *numberOfCheats, and saves the persistent data.
static void applyChanges(u32* numberOfCheats)
{
    u32 rootCursor;
    u32 rootTop;
    cheatListView_getRootPosition(&rootCursor, &rootTop);
    bool moved = rootCursor != gData->rootCursor || rootTop != gData->rootTop;
    gData->rootCursor = rootCursor;
    gData->rootTop = rootTop;
    if (gCheatsChanged)
    {
        menuFrame_setMessage("Applying cheats...");
        menuFrame_present();
        cheatData_takeError();
        bool allFit = activeCheats_update(numberOfCheats);
        menuFrame_setMessage(NULL);
        if (cheatData_takeError())
            menuFrame_showMessageAndWait("Error reading usrcheat.dat");
        else if (!allFit)
            menuFrame_showMessageAndWait("Too many cheats, some skipped");
    }
    if ((gCheatsChanged || moved) && !cheatData_save())
        menuFrame_showMessageAndWait("Error writing to the SD card");
    gCheatsChanged = false;
}

static void startTouchHook(void)
{
    menuTouch_start(gResident, (touch_hook_t*)((u8*)&cheatmenu_header + cheatmenu_header.touchHookOffset));
}

/// @brief Stops the touch hook. The arm7 does not run it anymore after the vblank, so its code may be replaced.
static void stopTouchHook(void)
{
    menuTouch_stop();
    waitVBlank();
}

/// @brief Applies the changes and starts the game again. Only returns if that is not possible.
static void restartGame(u32* numberOfCheats)
{
    if (!softReset_canRestartGame())
    {
        menuFrame_showMessage("This game cannot be restarted");
        return;
    }
    applyChanges(numberOfCheats);
    stopTouchHook();
    softReset_restartGame(*numberOfCheats);
    startTouchHook();
    menuFrame_showMessage("The game does not respond");
}

/// @brief Applies the changes and returns to Pico Launcher. Only returns if that is not possible.
static void returnToLauncher(u32* numberOfCheats)
{
    if (!softReset_canStartLauncher())
    {
        menuFrame_showMessage("Pico Launcher not found");
        return;
    }
    applyChanges(numberOfCheats);
    stopTouchHook();
    softReset_startLauncher();
    startTouchHook();
    menuFrame_showMessage("The game does not respond");
}

/// @brief Handles L, which leaves the game: a press starts it again, holding the key returns to Pico Launcher. Returns
///        whether L is in use, so that the other keys do nothing.
static bool handleLeaveKey(u32 keys, u32 pressed, u32* numberOfCheats)
{
    if (pressed & KEY_L)
    {
        sLeaveKeyFrames = 1;
        return true;
    }
    if (sLeaveKeyFrames == 0)
        return false;
    if (!(keys & KEY_L))
    {
        sLeaveKeyFrames = 0;
        menuFrame_setMessage(NULL);
        restartGame(numberOfCheats);
    }
    else if (++sLeaveKeyFrames == LAUNCHER_HINT_FRAMES)
    {
        menuFrame_setMessage("Keep holding L: Pico Launcher");
    }
    else if (sLeaveKeyFrames == LAUNCHER_HOLD_FRAMES)
    {
        sLeaveKeyFrames = 0;
        menuFrame_setMessage(NULL);
        returnToLauncher(numberOfCheats);
    }
    return true;
}

/// @brief Applies the changes when the menu is closed. Then waits until all keys and the pen are released, so that the
///        game does not react to them.
static void finishMenu(u32* numberOfCheats)
{
    applyChanges(numberOfCheats);
    while (menuKeys_read() != 0 || menuTouch_update()->down)
        menuFrame_present();
}

/// @brief Shows the menu until it is closed. If its changes change the number of cheats in the cheat list,
///        *numberOfCheats is updated.
static void runMenu(u32* numberOfCheats)
{
    // The sector cache is not in use before the first frame and after the last one, so its memory can hold the tiles of
    // the game on their way to the file and back.
    u32 bufferSectors;
    void* buffer = cheatData_getCacheMemory(&bufferSectors);
    waitVBlank();
    if (!menuUi_start(gResident, buffer, bufferSectors))
        return;

    startTouchHook();
    cheatListView_start();

    u32 previousKeys = menuKeys_read();
    // The combination that opened the menu can include L, which must not leave the game until it is released.
    bool hotkeyReleased = false;
    bool open = true;
    while (open)
    {
        if (gScreen == SCREEN_LIST)
            cheatListView_update();
        if (cheatData_takeError())
            menuFrame_showMessage("Error reading usrcheat.dat");
        menuFrame_present();

        u32 keys = menuKeys_read() | touchControl_update();
        u32 pressed = keys & ~previousKeys;
        previousKeys = keys;
        if (keys == 0)
            hotkeyReleased = true;
        switch (gScreen)
        {
            case SCREEN_LIST:
                if (!hotkeyReleased || !handleLeaveKey(keys, pressed, numberOfCheats))
                    open = cheatListView_handleKeys(keys, pressed);
                break;
            case SCREEN_DESCRIPTION:
                descriptionView_handleKeys(keys, pressed);
                break;
            case SCREEN_SEARCH_OPTIONS:
                searchView_handleOptionKeys(keys, pressed);
                break;
            default:
                searchView_handleResultKeys(keys, pressed);
                break;
        }
    }

    finishMenu(numberOfCheats);
    stopTouchHook();
    menuUi_stop(gResident, buffer, bufferSectors);
}

u32 cheatmenu_main(cheat_menu_resident_t* resident, u32 numberOfCheats)
{
    gResident = resident;
    gData = (cheat_menu_data_t*)((u8*)&cheatmenu_header + cheatmenu_header.dataOffset);
    runMenu(&numberOfCheats);
    return numberOfCheats;
}
