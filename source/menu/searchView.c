#include "searchView.h"
#include "cheatListView.h"
#include "menuFrame.h"
#include "menuKeys.h"
#include "menuLayout.h"
#include "numberEditor.h"
#include "searchFile.h"

// ---- Layout ----

// The screen with the settings of the search: the settings, a line, the actions, a line and a few rows that tell what
// to do next. The lines are lower than the other rows.
#define OPTION_X                (CONTENT_LEFT + 2)
#define OPTION_LINE_HEIGHT      7
#define OPTION_CHOICE_LEFT      124 // the arrows next to a value that Left and Right change
#define OPTION_CHOICE_RIGHT     234
#define SEARCH_HINT_ROWS        3
#define SEARCH_HINT_FIRST_Y     132
#define SEARCH_HINT_ROW_HEIGHT  12
// The columns of a row of the results: the address, the end of the value, and the lock with its text.
#define RESULT_ADDRESS_X        OPTION_X
#define RESULT_VALUE_RIGHT      166
#define RESULT_LOCK_X           184
#define RESULT_LOCK_TEXT_X      198

// The digits of a number can be touched up to this many pixels above and below their row. The arrows next to a value
// can be touched up to as many pixels at their left.
#define TOUCH_MARGIN            5

// The lock of a result can be touched from here on.
#define RESULT_LOCK_TOUCH_X     (RESULT_LOCK_X - 4)

// ---- State ----

/// @brief The options on the screen with the settings of the search, from the top.
enum
{
    OPTION_SIZE,
    OPTION_COMPARE,
    OPTION_VALUE,
    OPTION_SEARCH,
    OPTION_RESULTS,
    OPTION_NEW,
    OPTION_UNLOCK,
    OPTION_COUNT
};

// The selected option, and the selected and the first visible result.
static u32 sOptionCursor;
static u32 sResultCursor;
static u32 sResultTop;

/// @brief The progress that was last drawn.
static u32 sProgressPercent;

/// @brief The message with the number of results.
static char sMessageBuffer[MAX_DIGITS + 9];

/// @brief Formats "<count> result" or "<count> results". Returns its length.
static u32 formatResultCount(char* dst, u32 count)
{
    u32 length = menuText_formatNumber(dst, count);
    const char* unit = count == 1 ? " result" : " results";
    u32 unitLength = stringLength(unit);
    memcpy(&dst[length], unit, unitLength + 1);
    return length + unitLength;
}

/// @brief Writes the state of the cheat search back to the cheat search file. Returns false and shows an error on
///        failure.
static bool saveSearch(void)
{
    if (cheatSearch_save(&gSearch))
        return true;
    menuFrame_showMessage("Error writing to the SD card");
    return false;
}

/// @brief Returns the size of the values of the current search, or the size for the next search if none is running.
static u32 getSearchSize(void)
{
    return gSearch.valueSize != 0 ? gSearch.valueSize : gSearch.settingSize;
}

static bool canListResults(void)
{
    return gSearch.valueSize != 0 && gSearch.resultCount != 0 && gSearch.resultCount <= CHEAT_SEARCH_MAX_LISTED;
}

/// @brief Returns the current value of the given result in the memory of the game.
static u32 readResultValue(u32 address)
{
    return cheatSearch_readValue((const u8*)CHEAT_SEARCH_MEMORY_START, address - CHEAT_SEARCH_MEMORY_START,
        gSearch.valueSize);
}

// ---- Drawing ----

/// @brief Returns the height of the given option: the settings come first, and the actions follow after a line.
static u32 getOptionY(u32 option)
{
    return menuLayout_getRowY(option) + (option < OPTION_SEARCH ? 0 : OPTION_LINE_HEIGHT);
}

static const char* getSizeName(u32 size)
{
    switch (size)
    {
        case 1:     return "1 byte";
        case 2:     return "2 bytes";
        default:    return "4 bytes";
    }
}

static const char* getCompareName(u32 compare)
{
    switch (compare)
    {
        case CHEAT_SEARCH_UNKNOWN:      return "Unknown value";
        case CHEAT_SEARCH_EQUAL:        return "Equal to value";
        case CHEAT_SEARCH_CHANGED:      return "Changed";
        case CHEAT_SEARCH_UNCHANGED:    return "Unchanged";
        case CHEAT_SEARCH_INCREASED:    return "Increased";
        default:                        return "Decreased";
    }
}

/// @brief Returns the given row of the text that tells what to do next, on the screen with the settings of the search.
static const char* getSearchHint(u32 row)
{
    if (gSearch.valueSize == 0)
    {
        switch (row)
        {
            case 0:
                return gSearch.settingCompare == CHEAT_SEARCH_UNKNOWN ? "1. Search without knowing the value." :
                    "1. Search for the value in the game.";
            case 1:     return "2. Let it change in the game.";
            default:    return "3. Search again until few are left.";
        }
    }
    if (gSearch.resultCount == 0)
        return row == 0 ? "No results are left." : (row == 1 ? "Start a new search." : "");
    if (gSearch.resultCount > CHEAT_SEARCH_MAX_LISTED)
    {
        // The last row matches CHEAT_SEARCH_MAX_LISTED.
        switch (row)
        {
            case 0:     return "Let the value change in the game,";
            case 1:     return "then search again. The results can";
            default:    return "be shown when at most 128 are left.";
        }
    }
    switch (row)
    {
        case 0:     return "Show the results to change a value,";
        case 1:     return "or to lock it so that it always";
        default:    return "keeps that value.";
    }
}

const char* searchView_getKeys(void)
{
    if (gScreen == SCREEN_SEARCH_RESULTS)
    {
        if (numberEditor_isOpen())
            return KEY_ICON_LEFT_RIGHT "Digit" KEY_ICON_UP_DOWN "Change" KEY_ICON_A "Write" KEY_ICON_B "Back";
        return cheatSearch_findLock(&gSearch, gSearch.results[sResultCursor]) >= 0 ?
            KEY_ICON_A "Edit" KEY_ICON_START "Unlock" KEY_ICON_B "Back" :
            KEY_ICON_A "Edit" KEY_ICON_START "Lock" KEY_ICON_B "Back";
    }
    if (numberEditor_isOpen())
        return KEY_ICON_LEFT_RIGHT "Digit" KEY_ICON_UP_DOWN "Change" KEY_ICON_A "OK" KEY_ICON_B "Back";
    if (sOptionCursor == OPTION_SIZE || sOptionCursor == OPTION_COMPARE)
        return KEY_ICON_UP_DOWN "Move" KEY_ICON_LEFT_RIGHT "Change" KEY_ICON_B "Back";
    return KEY_ICON_UP_DOWN "Move" KEY_ICON_A "Select" KEY_ICON_B "Back";
}

/// @brief Returns the position of the first digit of the edited number.
static u32 getEditorX(void)
{
    u32 width = numberEditor_getWidth();
    return gScreen == SCREEN_SEARCH_RESULTS ? RESULT_VALUE_RIGHT - width :
        (OPTION_CHOICE_LEFT + OPTION_CHOICE_RIGHT - width) >> 1;
}

u32 searchView_getBarY(void)
{
    return gScreen == SCREEN_SEARCH_RESULTS ? menuLayout_getRowY(RESULT_FIRST_ROW + sResultCursor - sResultTop) :
        getOptionY(sOptionCursor);
}

/// @brief Writes the value of an option in the middle between the arrows.
static void putOptionValue(text_row_t* row, const char* value, u32 color)
{
    u32 x = (OPTION_CHOICE_LEFT + OPTION_CHOICE_RIGHT - menuUi_getTextWidth(value)) >> 1;
    menuUi_putText(row, x, value, OPTION_CHOICE_RIGHT, color);
}

/// @brief Writes the value of an option that Left and Right change, between arrows if it can be changed.
static void putChoice(text_row_t* row, const char* name, bool changeable)
{
    putOptionValue(row, name, changeable ? COLOR_CYAN : COLOR_DISABLED);
    if (changeable)
    {
        menuUi_putText(row, OPTION_CHOICE_LEFT, SYMBOL_LEFT, OPTION_CHOICE_RIGHT, COLOR_DIM);
        menuUi_putTextRight(row, OPTION_CHOICE_RIGHT, SYMBOL_RIGHT, COLOR_DIM);
    }
}

/// @brief Draws an option. Options that cannot be used at the moment are dark, and the search itself stands out.
static void drawOption(u32 option)
{
    text_row_t row;
    menuUi_beginRow(&row, getOptionY(option) + ROW_TEXT_OFFSET, option == sOptionCursor);
    bool started = gSearch.valueSize != 0;
    bool enabled = true;
    u32 color = COLOR_WHITE;
    const char* label;
    char number[MAX_DIGITS + 8];
    switch (option)
    {
        case OPTION_SIZE:
            label = "Value size";
            putChoice(&row, getSizeName(getSearchSize()), !started);
            break;
        case OPTION_COMPARE:
            label = "Search for";
            putChoice(&row, getCompareName(gSearch.settingCompare), true);
            break;
        case OPTION_VALUE:
            label = "Value";
            enabled = cheatSearch_usesValue(gSearch.settingCompare);
            if (numberEditor_isOpen())
            {
                numberEditor_put(&row, getEditorX());
            }
            else
            {
                menuText_formatNumber(number, gSearch.settingValue);
                putOptionValue(&row, enabled ? number : "-", enabled ? COLOR_CYAN : COLOR_DISABLED);
            }
            break;
        case OPTION_SEARCH:
            label = started ? "Search again" : "Start search";
            color = COLOR_YELLOW;
            break;
        case OPTION_RESULTS:
            label = "Show results";
            enabled = canListResults();
            break;
        case OPTION_NEW:
            label = "New search";
            enabled = started;
            break;
        default:
            label = "Unlock all values";
            enabled = gSearch.lockCount != 0;
            if (enabled)
            {
                static const char sUnit[] = " locked";
                u32 length = menuText_formatNumber(number, gSearch.lockCount);
                memcpy(&number[length], sUnit, sizeof(sUnit));
                putOptionValue(&row, number, COLOR_GREEN);
            }
            break;
    }
    menuUi_putText(&row, OPTION_X, label, OPTION_CHOICE_LEFT, enabled ? color : COLOR_DISABLED);
    menuUi_endRow(&row);
}

void searchView_drawOptions(void)
{
    for (u32 option = 0; option < OPTION_COUNT; option++)
    {
        if (option == OPTION_SEARCH)
            menuLayout_drawLine(getOptionY(option) - (OPTION_LINE_HEIGHT + 1) / 2);
        drawOption(option);
    }
    menuLayout_drawLine(getOptionY(OPTION_COUNT) + OPTION_LINE_HEIGHT / 2);
    for (u32 i = 0; i < SEARCH_HINT_ROWS; i++)
    {
        text_row_t row;
        menuUi_beginRow(&row, SEARCH_HINT_FIRST_Y + i * SEARCH_HINT_ROW_HEIGHT, false);
        menuUi_putText(&row, OPTION_X, getSearchHint(i), CONTENT_RIGHT, COLOR_TEXT);
        menuUi_endRow(&row);
    }
}

/// @brief Draws the given result: its address, its current value and whether it is locked.
static void drawResult(u32 entry, int textY)
{
    u32 address = gSearch.results[entry];
    bool selected = entry == sResultCursor;
    text_row_t row;
    menuUi_beginRow(&row, textY, selected);
    char text[MAX_DIGITS + 1];
    menuText_formatHex(text, address);
    menuUi_putDigits(&row, RESULT_ADDRESS_X, text, HEX_DIGIT_WIDTH, COLOR_TEXT);
    if (selected && numberEditor_isOpen())
    {
        numberEditor_put(&row, getEditorX());
    }
    else
    {
        u32 length = menuText_formatNumber(text, readResultValue(address));
        menuUi_putDigits(&row, RESULT_VALUE_RIGHT - length * DIGIT_WIDTH, text, DIGIT_WIDTH, COLOR_WHITE);
    }
    if (cheatSearch_findLock(&gSearch, address) >= 0)
    {
        menuUi_putText(&row, RESULT_LOCK_X, SYMBOL_LOCK, CONTENT_RIGHT, COLOR_GREEN);
        menuUi_putText(&row, RESULT_LOCK_TEXT_X, "Locked", CONTENT_RIGHT, COLOR_GREEN);
    }
    menuUi_endRow(&row);
}

void searchView_drawResults(void)
{
    text_row_t row;
    menuUi_beginRow(&row, menuLayout_getRowY(0) + ROW_TEXT_OFFSET, false);
    menuUi_putText(&row, RESULT_ADDRESS_X, "Address", CONTENT_RIGHT, COLOR_DIM);
    menuUi_putTextRight(&row, RESULT_VALUE_RIGHT, "Value", COLOR_DIM);
    menuUi_endRow(&row);
    for (u32 i = 0; i < RESULT_VISIBLE_ROWS && sResultTop + i < gSearch.resultCount; i++)
        drawResult(sResultTop + i, menuLayout_getRowY(RESULT_FIRST_ROW + i) + ROW_TEXT_OFFSET);
}

void searchView_drawHeader(text_row_t* row)
{
    if (gScreen == SCREEN_SEARCH_RESULTS)
    {
        menuUi_putTitle(row, TITLE_RESULTS);
        menuLayout_putPosition(row, sResultCursor + 1, gSearch.resultCount);
        return;
    }
    menuUi_putTitle(row, TITLE_CHEAT_SEARCH);
    if (gSearch.valueSize != 0)
    {
        char text[MAX_DIGITS + 9];
        formatResultCount(text, gSearch.resultCount);
        menuUi_putTextRight(row, HEADER_RIGHT, text, COLOR_HEADER_TEXT);
    }
}

// ---- Progress ----

static void drawSearchProgress(u32 percent)
{
    static const char sPrefix[] = "Searching... ";
    char text[sizeof(sPrefix) + MAX_DIGITS + 1];
    memcpy(text, sPrefix, sizeof(sPrefix) - 1);
    u32 length = sizeof(sPrefix) - 1 + menuText_formatNumber(&text[sizeof(sPrefix) - 1], percent);
    text[length++] = '%';
    text[length] = 0;
    menuUi_drawProgress(text, percent);
}

/// @brief Shows the header and the progress of a search, which does not present frames.
static void startSearchProgress(void)
{
    menuUi_beginFrame();
    menuUi_setBar(false, 0);
    menuUi_setThumb(false, 0);
    menuFrame_drawHeader();
    sProgressPercent = 0;
    drawSearchProgress(0);
}

void cheatSearch_reportProgress(u32 done, u32 total)
{
    u32 percent = divide(done * 100, total);
    if (percent == sProgressPercent)
        return;
    sProgressPercent = percent;
    drawSearchProgress(percent);
}

// ---- Settings ----

void searchView_open(void)
{
    if (!searchFile_isAvailable())
    {
        menuFrame_showMessage("Cheat search not available");
        return;
    }
    if (!searchFile_load())
    {
        menuFrame_showMessage("Error reading the SD card");
        return;
    }
    gScreen = SCREEN_SEARCH_OPTIONS;
    numberEditor_close();
    sOptionCursor = gSearch.valueSize != 0 ? OPTION_COMPARE : OPTION_SIZE;
}

/// @brief Returns to the list. The settings are saved for the next time.
static void closeSearch(void)
{
    gScreen = SCREEN_LIST;
    numberEditor_close();
    saveSearch();
    cheatListView_resetAnimation();
}

/// @brief Selects the next or the previous size of the values, before the first search.
static void changeSize(int direction)
{
    if (gSearch.valueSize != 0)
    {
        menuFrame_showMessage("Start a new search to change");
        return;
    }
    u32 size = gSearch.settingSize;
    if (direction > 0)
        size = size == 4 ? 1 : size << 1;
    else
        size = size == 1 ? 4 : size >> 1;
    gSearch.settingSize = size;
    u32 max = cheatSearch_getMaxValue(size);
    if (gSearch.settingValue > max)
        gSearch.settingValue = max;
}

/// @brief Selects the next or the previous comparison that the next search can use.
static void changeCompare(int direction)
{
    u32 compare = gSearch.settingCompare;
    do
    {
        if (direction > 0)
            compare = compare + 1 == CHEAT_SEARCH_COMPARE_COUNT ? 0 : compare + 1;
        else
            compare = compare == 0 ? CHEAT_SEARCH_COMPARE_COUNT - 1 : compare - 1;
    } while (!cheatSearch_isCompareAllowed(&gSearch, compare));
    gSearch.settingCompare = compare;
}

static void runSearch(void)
{
    startSearchProgress();
    u32 menuStart = gResident->menuAddress;
    u32 menuEnd = menuStart + gResident->imageSectors * CHEAT_MENU_SECTOR_SIZE;
    bool ok = cheatSearch_run(&gSearch, (const u8*)CHEAT_SEARCH_MEMORY_START, gResident->searchMemorySize, menuStart,
        menuEnd);
    // After a search for every value, the next search compares with the previous values.
    if (!cheatSearch_isCompareAllowed(&gSearch, gSearch.settingCompare))
        gSearch.settingCompare = CHEAT_SEARCH_CHANGED;
    if (!ok || !cheatSearch_save(&gSearch))
    {
        menuFrame_showMessage("Error accessing the SD card");
        return;
    }
    if (gSearch.resultCount == 0)
    {
        menuFrame_showMessage("No results");
        return;
    }
    formatResultCount(sMessageBuffer, gSearch.resultCount);
    menuFrame_showMessage(sMessageBuffer);
    if (canListResults())
        sOptionCursor = OPTION_RESULTS;
}

static void openResults(void)
{
    if (!canListResults())
    {
        if (gSearch.valueSize == 0)
            menuFrame_showMessage("Start a search first");
        else
            menuFrame_showMessage(gSearch.resultCount == 0 ? "No results" : "Too many results, search again");
        return;
    }
    gScreen = SCREEN_SEARCH_RESULTS;
    numberEditor_close();
    sResultCursor = 0;
    sResultTop = 0;
}

void searchView_handleOptionKeys(u32 keys, u32 pressed)
{
    if (numberEditor_isOpen())
    {
        if (numberEditor_handleKeys(keys, pressed) == NUMBER_EDITOR_CONFIRMED)
            gSearch.settingValue = numberEditor_getValue(getSearchSize());
        return;
    }
    if (pressed & (KEY_B | KEY_R))
    {
        closeSearch();
        return;
    }

    u32 directions = menuKeys_repeatDirections(keys, pressed);
    if (directions & KEY_UP)
        sOptionCursor = sOptionCursor == 0 ? OPTION_COUNT - 1 : sOptionCursor - 1;
    else if (directions & KEY_DOWN)
        sOptionCursor = sOptionCursor + 1 == OPTION_COUNT ? 0 : sOptionCursor + 1;
    else if (directions & (KEY_LEFT | KEY_RIGHT))
    {
        int direction = (directions & KEY_RIGHT) ? 1 : -1;
        if (sOptionCursor == OPTION_SIZE)
            changeSize(direction);
        else if (sOptionCursor == OPTION_COMPARE)
            changeCompare(direction);
    }

    if (!(pressed & KEY_A))
        return;
    switch (sOptionCursor)
    {
        case OPTION_SIZE:
            changeSize(1);
            break;
        case OPTION_COMPARE:
            changeCompare(1);
            break;
        case OPTION_VALUE:
            if (cheatSearch_usesValue(gSearch.settingCompare))
                numberEditor_start(gSearch.settingValue, getSearchSize());
            else
                menuFrame_showMessage("This search uses no value");
            break;
        case OPTION_SEARCH:
            runSearch();
            break;
        case OPTION_RESULTS:
            openResults();
            break;
        case OPTION_NEW:
            if (gSearch.valueSize != 0)
            {
                cheatSearch_reset(&gSearch);
                sOptionCursor = OPTION_SIZE;
                if (saveSearch())
                    menuFrame_showMessage("New search");
            }
            break;
        default:
            if (gSearch.lockCount != 0)
            {
                gSearch.lockCount = 0;
                gCheatsChanged = true;
                if (saveSearch())
                    menuFrame_showMessage("All values unlocked");
            }
            break;
    }
}

// ---- Results ----

u32 searchView_getResultCursor(void)
{
    return sResultCursor;
}

u32 searchView_getResultTop(void)
{
    return sResultTop;
}

void searchView_setResultCursor(int cursor)
{
    int count = gSearch.resultCount;
    if (cursor >= count)
        cursor = count - 1;
    if (cursor < 0)
        cursor = 0;
    sResultCursor = cursor;
    if (sResultCursor < sResultTop)
        sResultTop = sResultCursor;
    else if (sResultCursor >= sResultTop + RESULT_VISIBLE_ROWS)
        sResultTop = sResultCursor - RESULT_VISIBLE_ROWS + 1;
}

/// @brief Writes a value to the memory of the game. The cheat engine on the arm7 does not see the data cache of the
///        arm9.
static void writeGameValue(u32 address, u32 value, u32 size)
{
    if (size == 1)
        *(vu8*)address = value;
    else if (size == 2)
        *(vu16*)address = value;
    else
        *(vu32*)address = value;
    cheatmenu_cleanDataCache((const void*)address, size);
}

/// @brief Locks the selected result with its current value, or unlocks it. The cheats are updated when the menu is
///        closed.
static void toggleLock(u32 address)
{
    const char* message = "Value unlocked";
    if (cheatSearch_findLock(&gSearch, address) >= 0)
    {
        cheatSearch_unlock(&gSearch, address);
    }
    else if (cheatSearch_lock(&gSearch, address, readResultValue(address), gSearch.valueSize))
    {
        message = "Value locked";
    }
    else
    {
        menuFrame_showMessage("Too many locked values");
        return;
    }
    gCheatsChanged = true;
    if (saveSearch())
        menuFrame_showMessage(message);
}

void searchView_handleResultKeys(u32 keys, u32 pressed)
{
    u32 address = gSearch.results[sResultCursor];
    u32 size = gSearch.valueSize;
    if (numberEditor_isOpen())
    {
        if (numberEditor_handleKeys(keys, pressed) != NUMBER_EDITOR_CONFIRMED)
            return;
        u32 value = numberEditor_getValue(size);
        writeGameValue(address, value, size);
        // A locked value keeps the new value.
        if (cheatSearch_findLock(&gSearch, address) >= 0)
        {
            cheatSearch_lock(&gSearch, address, value, size);
            gCheatsChanged = true;
            if (!saveSearch())
                return;
        }
        menuFrame_showMessage("Value written");
        return;
    }
    if (pressed & KEY_B)
    {
        gScreen = SCREEN_SEARCH_OPTIONS;
        return;
    }

    u32 directions = menuKeys_repeatDirections(keys, pressed);
    int count = gSearch.resultCount;
    if (directions & KEY_LEFT)
        searchView_setResultCursor((int)sResultCursor - RESULT_VISIBLE_ROWS);
    else if (directions & KEY_RIGHT)
        searchView_setResultCursor((int)sResultCursor + RESULT_VISIBLE_ROWS);
    else if (directions & KEY_UP)
        searchView_setResultCursor(sResultCursor == 0 ? count - 1 : (int)sResultCursor - 1);
    else if (directions & KEY_DOWN)
        searchView_setResultCursor((int)sResultCursor + 1 == count ? 0 : (int)sResultCursor + 1);
    else if (pressed & KEY_A)
        numberEditor_start(readResultValue(address), size);
    else if (pressed & KEY_START)
        toggleLock(address);
}

// ---- Touch screen ----

u32 searchView_touchDigit(u32 x, u32 y)
{
    u32 left = getEditorX();
    u32 top = searchView_getBarY();
    if (x < left || x >= left + numberEditor_getWidth() || y + TOUCH_MARGIN < top ||
        y >= top + ROW_HEIGHT + TOUCH_MARGIN)
        return 0;
    return numberEditor_touch(x - left);
}

u32 searchView_touchOption(u32 x, u32 y)
{
    for (u32 option = 0; option < OPTION_COUNT; option++)
    {
        if (y - getOptionY(option) >= ROW_HEIGHT)
            continue;
        sOptionCursor = option;
        // The left half of a value that Left and Right change is the previous one.
        bool previous = option <= OPTION_COMPARE && x >= OPTION_CHOICE_LEFT - TOUCH_MARGIN &&
            x < (OPTION_CHOICE_LEFT + OPTION_CHOICE_RIGHT) / 2;
        return previous ? KEY_LEFT : KEY_A;
    }
    return 0;
}

u32 searchView_touchResult(u32 x, u32 y)
{
    if (y < menuLayout_getRowY(RESULT_FIRST_ROW))
        return 0;
    u32 row = divide(y - menuLayout_getRowY(RESULT_FIRST_ROW), ROW_HEIGHT);
    u32 entry = sResultTop + row;
    if (row >= RESULT_VISIBLE_ROWS || entry >= gSearch.resultCount)
        return 0;
    searchView_setResultCursor(entry);
    return x >= RESULT_LOCK_TOUCH_X ? KEY_START : KEY_A;
}
