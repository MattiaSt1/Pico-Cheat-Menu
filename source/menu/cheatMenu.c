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
//   - menuUi draws rows of text with sprites on the sub engine, with the tiles of menuTiles.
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
#include "touchControl.h"

/// @brief Called by cheatmenu_entry in entry.s with the number of cheats in the cheat list, including the marker.
///        Returns the new number.
u32 cheatmenu_main(cheat_menu_resident_t* resident, u32 numberOfCheats);

/// @brief See menuState.h.
cheat_menu_resident_t* gResident;
cheat_menu_data_t* gData;
u32 gScreen;
bool gCheatsChanged;

/// @brief Applies the changes, which can change *numberOfCheats, and saves the persistent data. Then waits until all
///        keys and the pen are released, so that the game does not react to them.
static void finishMenu(u32* numberOfCheats)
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

    menuTouch_start(gResident, (touch_hook_t*)((u8*)&cheatmenu_header + cheatmenu_header.touchHookOffset));
    cheatListView_start();

    u32 previousKeys = menuKeys_read();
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
        switch (gScreen)
        {
            case SCREEN_LIST:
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
    // After the vblank, the arm7 does not run the touch hook anymore, so the resident part may replace the menu image.
    menuTouch_stop();
    waitVBlank();
    menuUi_stop(gResident, buffer, bufferSectors);
}

u32 cheatmenu_main(cheat_menu_resident_t* resident, u32 numberOfCheats)
{
    gResident = resident;
    gData = (cheat_menu_data_t*)((u8*)&cheatmenu_header + cheatmenu_header.dataOffset);
    runMenu(&numberOfCheats);
    return numberOfCheats;
}
