#include "menuFrame.h"
#include "cheatListView.h"
#include "descriptionView.h"
#include "gameSettingsView.h"
#include "menuArm7.h"
#include "menuClock.h"
#include "menuState.h"
#include "myCheatView.h"
#include "nameEditor.h"
#include "optionsView.h"
#include "resultView.h"
#include "searchView.h"

#define REG_SCFG_CLK            (*(vu32*)0x04004004)
#define REG_SCFG_EXT            (*(vu32*)0x04004008)
#define SCFG_CLK_CPU_134_MHZ    (1 << 0)
#define SCFG_EXT_UNLOCKED       (1u << 31) // the registers can be read

// Number of vblank lines that drawFrame needs at least before the first line is displayed.
#define VBLANK_DRAW_LINES       12
// Frames that a message is shown.
#define MESSAGE_FRAMES          120

// The message in the footer, if any, and the number of frames until it disappears (0 to keep it).
static const char* sMessage;
static u32 sMessageTimer;

void menuFrame_showMessage(const char* message)
{
    sMessage = message;
    sMessageTimer = MESSAGE_FRAMES;
}

void menuFrame_setMessage(const char* message)
{
    sMessage = message;
    sMessageTimer = 0;
}

void menuFrame_drawHeader(void)
{
    text_row_t row;
    menuUi_beginHeader(&row);
    menuClock_draw(&row);
    if (nameEditor_isOpen())
        nameEditor_drawHeader(&row);
    else if (gScreen == SCREEN_LIST)
        cheatListView_drawHeader(&row);
    else if (gScreen == SCREEN_DESCRIPTION)
        menuUi_putTitle(&row, TITLE_DESCRIPTION);
    else if (gScreen == SCREEN_OPTIONS)
        optionsView_drawHeader(&row);
    else if (gScreen == SCREEN_GAME_SETTINGS)
        menuUi_putTitle(&row, TITLE_GAME_SETTINGS);
    else if (gScreen == SCREEN_RESULT)
        menuUi_putTitle(&row, TITLE_RESULT);
    else if (gScreen == SCREEN_MY_CHEAT)
        myCheatView_drawHeader(&row);
    else
        searchView_drawHeader(&row);
    menuUi_endRow(&row);
}

/// @brief Returns the color of the mode in which the console runs the game. It is green if a DS game runs at the 134
///        MHz of a DSi. It is red if a game with DSi features runs in DS mode although the console is a DSi, or if it
///        runs at 67 MHz in DSi mode.
static u32 getModeColor(void)
{
    if (gResident->dsiMode)
    {
        // In DSi mode, the game chooses the clock itself and can change it at any time.
        bool slow = (REG_SCFG_EXT & SCFG_EXT_UNLOCKED) && !(REG_SCFG_CLK & SCFG_CLK_CPU_134_MHZ);
        return slow ? COLOR_RED : COLOR_DISABLED;
    }
    if (gResident->dsiGame)
        return COLOR_RED;
    return gResident->cpuBoost ? COLOR_GREEN : COLOR_DISABLED;
}

/// @brief Draws the footer of the open screen: the current message or the keys of the screen, and in the corner the
///        mode in which the console runs the game (\see getModeColor).
static void drawFooter(void)
{
    text_row_t row;
    menuUi_beginRow(&row, FOOTER_TEXT_Y, false);
    menuUi_putTextRight(&row, FOOTER_RIGHT, gResident->dsiMode ? "DSi" : "DS", getModeColor());
    if (sMessage)
        menuUi_putTextCentered(&row, sMessage, COLOR_YELLOW);
    else if (nameEditor_isOpen())
        nameEditor_putKeys(&row);
    else if (gScreen == SCREEN_LIST)
        cheatListView_putKeys(&row);
    else if (gScreen == SCREEN_DESCRIPTION)
        menuUi_putKeys(&row, FOOTER_LEFT, descriptionView_getKeys(), COLOR_TEXT);
    else if (gScreen == SCREEN_MY_CHEAT)
        myCheatView_putKeys(&row);
    else if (gScreen == SCREEN_OPTIONS)
        optionsView_putKeys(&row);
    else if (gScreen == SCREEN_GAME_SETTINGS)
        gameSettingsView_putKeys(&row);
    else if (gScreen == SCREEN_RESULT)
        resultView_putKeys(&row);
    else
        searchView_putKeys(&row);
    menuUi_endRow(&row);
}

/// @brief Places the selection bar behind the selected row and the thumb of the scrollbar, or hides them.
static void drawSelection(void)
{
    if (nameEditor_isOpen())
    {
        nameEditor_drawSelection();
    }
    else if (gScreen == SCREEN_LIST)
    {
        cheatListView_drawSelection();
    }
    else if (gScreen == SCREEN_DESCRIPTION)
    {
        descriptionView_drawSelection();
    }
    else if (gScreen == SCREEN_MY_CHEAT)
    {
        myCheatView_drawSelection();
    }
    else if (gScreen == SCREEN_OPTIONS || gScreen == SCREEN_GAME_SETTINGS)
    {
        menuUi_setBar(false, 0);
        menuUi_setThumb(false, 0);
    }
    else if (gScreen == SCREEN_RESULT)
    {
        resultView_drawSelection();
    }
    else
    {
        searchView_drawSelection();
    }
}

/// @brief Draws one frame of the menu. Must be called in vblank, see menuUi.h.
static void drawFrame(void)
{
    menuUi_beginFrame();
    menuUi_showIcons(gScreen == SCREEN_OPTIONS);
    drawSelection();
    menuFrame_drawHeader();
    menuUi_showMemoryRow(gScreen == SCREEN_LIST && cheatListView_hasRows());
    // The name editor takes the place of the screen that opened it.
    if (nameEditor_isOpen())
    {
        nameEditor_draw();
        drawFooter();
        return;
    }
    switch (gScreen)
    {
        case SCREEN_LIST:
            cheatListView_draw();
            break;
        case SCREEN_DESCRIPTION:
            descriptionView_draw();
            break;
        case SCREEN_OPTIONS:
            optionsView_draw();
            break;
        case SCREEN_GAME_SETTINGS:
            gameSettingsView_draw();
            break;
        case SCREEN_SEARCH_OPTIONS:
            searchView_drawOptions();
            break;
        case SCREEN_RESULT:
            resultView_draw();
            break;
        case SCREEN_MY_CHEAT:
            myCheatView_draw();
            break;
        default:
            searchView_drawResults();
            break;
    }
    drawFooter();
}

void menuFrame_present(void)
{
    menuArm7_update();
    menuClock_update();
    cheatListView_animate();
    if (sMessageTimer != 0 && --sMessageTimer == 0)
        sMessage = NULL;
    // The previous frame was finished before vblank, so this is the next vblank. Not waiting for its start avoids
    // losing a frame when the work for this frame took a few lines.
    while (REG_VCOUNT < 192 || REG_VCOUNT > 262 - VBLANK_DRAW_LINES);
    drawFrame();
}

void menuFrame_showMessageAndWait(const char* message)
{
    menuFrame_showMessage(message);
    while (sMessageTimer != 0)
        menuFrame_present();
}
