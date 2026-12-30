#include "optionsView.h"
#include "gameSettingsView.h"
#include "menuIcons.h"
#include "menuKeys.h"
#include "menuLayout.h"
#include "menuState.h"
#include "searchFile.h"
#include "searchView.h"
#include "softReset.h"

// A grid of icons, which has room for two more options, and two rows with an explanation.
#define GRID_COLUMNS            3
#define GRID_ROWS               2
#define GRID_X                  ((SCREEN_WIDTH - (GRID_COLUMNS - 1) * GRID_COLUMN_WIDTH - ICON_WIDTH) / 2)
#define GRID_Y                  28
#define GRID_COLUMN_WIDTH       (ICON_WIDTH + 6)
#define GRID_ROW_HEIGHT         (ICON_HEIGHT + 1)
#define HINT_ROWS               2
#define HINT_X                  16
#define HINT_FIRST_Y            137
#define HINT_ROW_HEIGHT         13

/// @brief The options, in the order of the grid.
enum
{
    OPTION_SEARCH,
    OPTION_SETTINGS,
    OPTION_RESTART,
    OPTION_LAUNCHER,
    OPTION_COUNT
};

/// @brief The first option in the last row of the grid.
#define GRID_LAST_ROW           ((OPTION_COUNT - 1) / GRID_COLUMNS * GRID_COLUMNS)

_Static_assert(OPTION_COUNT <= GRID_COLUMNS * GRID_ROWS, "The options fit in the grid");

static const struct
{
    u8 title;
    u8 icon;
} sOptions[OPTION_COUNT] =
{
    { TITLE_CHEAT_SEARCH, MENU_ICON_SEARCH },
    { TITLE_GAME_SETTINGS, MENU_ICON_SETTINGS },
    { TITLE_RESTART_GAME, MENU_ICON_RESTART },
    { TITLE_PICO_LAUNCHER, MENU_ICON_LAUNCHER }
};

static u32 sCursor;
/// @brief Whether the next press of A leaves the game.
static bool sLeaveConfirmed;

void optionsView_open(void)
{
    gScreen = SCREEN_OPTIONS;
    sCursor = OPTION_SEARCH;
    sLeaveConfirmed = false;
}

/// @brief Returns whether an option can be used. The others can be selected, to see why they cannot be used.
static bool isEnabled(u32 option)
{
    switch (option)
    {
        case OPTION_SEARCH:         return searchFile_isAvailable();
        case OPTION_SETTINGS:       return true;
        case OPTION_RESTART:        return softReset_canRestartGame();
        default:                    return softReset_canStartLauncher();
    }
}

/// @brief Returns the given row of the explanation of the selected option.
static const char* getHint(u32 row)
{
    bool first = row == 0;
    bool enabled = isEnabled(sCursor);
    switch (sCursor)
    {
        case OPTION_SEARCH:
            if (!enabled)
                return first ? "The cheat search is not available." : "";
            return first ? "Finds a value of the game, such as your" : "money, to change it or save it as a cheat.";
        case OPTION_SETTINGS:
            return first ? "Shows the settings that this game uses." : "";
        case OPTION_RESTART:
            if (!enabled)
                return first ? "This game cannot be restarted" : "from the menu.";
            break;
        default:
            if (!enabled)
                return first ? "Pico Launcher was not found" : "on the SD card.";
            break;
    }
    if (sLeaveConfirmed)
        return first ? "Everything since the last save is lost." : "Press A again to leave the game.";
    if (sCursor == OPTION_RESTART)
        return first ? "Starts the game again." : "Save in the game first.";
    return first ? "Returns to Pico Launcher." : "Save in the game first.";
}

void optionsView_drawHeader(text_row_t* row)
{
    menuUi_putTitle(row, sOptions[sCursor].title);
}

void optionsView_draw(void)
{
    text_row_t row;
    int y = GRID_Y;
    for (u32 first = 0; first < OPTION_COUNT; first += GRID_COLUMNS, y += GRID_ROW_HEIGHT)
    {
        u32 x = GRID_X;
        menuUi_beginIconRow(&row, y);
        for (u32 i = first; i < first + GRID_COLUMNS && i < OPTION_COUNT; i++, x += GRID_COLUMN_WIDTH)
            menuUi_putIcon(&row, x, sOptions[i].icon, i == sCursor, isEnabled(i));
        menuUi_endRow(&row);
    }
    for (u32 i = 0; i < HINT_ROWS; i++)
    {
        menuUi_beginRow(&row, HINT_FIRST_Y + i * HINT_ROW_HEIGHT, false);
        menuUi_putText(&row, HINT_X, getHint(i), SCREEN_WIDTH - 8, sLeaveConfirmed ? COLOR_YELLOW : COLOR_TEXT);
        menuUi_endRow(&row);
    }
}

void optionsView_putKeys(text_row_t* row)
{
    menuLayout_putMainKeys(row, KEY_ICON_A "Select");
}

/// @brief Selects the next icon in the given direction. Left and Right go through all icons.
static void moveCursor(u32 directions)
{
    if (directions & KEY_LEFT)
        sCursor = sCursor == 0 ? OPTION_COUNT - 1 : sCursor - 1;
    else if (directions & KEY_RIGHT)
        sCursor = sCursor + 1 == OPTION_COUNT ? 0 : sCursor + 1;
    else if ((directions & KEY_UP) && sCursor >= GRID_COLUMNS)
        sCursor -= GRID_COLUMNS;
    // The last row can be shorter than the others.
    else if ((directions & KEY_DOWN) && sCursor < GRID_LAST_ROW)
        sCursor = sCursor + GRID_COLUMNS < OPTION_COUNT ? sCursor + GRID_COLUMNS : OPTION_COUNT - 1;
}

u32 optionsView_handleKeys(u32 keys, u32 pressed)
{
    if (pressed & KEY_B)
    {
        gScreen = SCREEN_LIST;
        return OPTIONS_CONTINUE;
    }
    u32 directions = menuKeys_repeatDirections(keys, pressed);
    if (directions != 0)
    {
        moveCursor(directions);
        sLeaveConfirmed = false;
        return OPTIONS_CONTINUE;
    }
    if (!(pressed & KEY_A) || !isEnabled(sCursor))
        return OPTIONS_CONTINUE;
    switch (sCursor)
    {
        case OPTION_SEARCH:
            searchView_open();
            return OPTIONS_CONTINUE;
        case OPTION_SETTINGS:
            gameSettingsView_open();
            return OPTIONS_CONTINUE;
        default:
            break;
    }
    sLeaveConfirmed = !sLeaveConfirmed;
    if (sLeaveConfirmed)
        return OPTIONS_CONTINUE;
    return sCursor == OPTION_RESTART ? OPTIONS_RESTART_GAME : OPTIONS_START_LAUNCHER;
}
