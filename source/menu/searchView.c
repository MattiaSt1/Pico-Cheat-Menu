#include "searchView.h"
#include "cheatData.h"
#include "menuFrame.h"
#include "menuKeys.h"
#include "menuLayout.h"
#include "myCheats.h"
#include "numberEditor.h"
#include "optionsView.h"
#include "resultView.h"
#include "searchFile.h"

// ---- Layout ----

// The screen with the settings of the search: the number of results, a line, the fields, the button that searches, a
// row with the other buttons and two rows with instructions. The positions are those of the boxes.
#define OPTION_X                16
#define OPTION_WIDTH            (SCREEN_WIDTH - 2 * (OPTION_X - 4))
#define COUNT_TEXT_Y            32
#define COUNT_LINE_Y            45
#define FIELD_FIRST_Y           53
#define FIELD_ROW_HEIGHT        17
#define FIELD_X                 104
#define FIELD_WIDTH             (OPTION_X - 4 + OPTION_WIDTH - FIELD_X)
#define SEARCH_BUTTON_Y         107
#define BUTTON_ROW_Y            124
#define BUTTON_GAP              6
#define HINT_ROWS               2
#define HINT_FIRST_Y            145
#define HINT_ROW_HEIGHT         12
// The screen with the results: the names of the columns, and a row with a box for each result.
#define RESULT_HEADER_TEXT_Y    28
#define RESULT_FIRST_Y          39
#define RESULT_BOX_X            10
#define RESULT_BOX_WIDTH        230
#define RESULT_LOCK_X           15
#define RESULT_ADDRESS_X        30
#define RESULT_VALUE_RIGHT      172
#define RESULT_NAME_X           184
#define RESULT_NAME_RIGHT       (RESULT_BOX_X + RESULT_BOX_WIDTH - 2)

// ---- State ----

/// @brief The options on the screen with the settings of the search, from the top.
enum
{
    OPTION_COMPARE,
    OPTION_VALUE,
    OPTION_SIZE,
    OPTION_SEARCH, // the buttons after this one are next to each other
    OPTION_RESULTS,
    OPTION_UNDO,
    OPTION_NEW,
    OPTION_UNLOCK,
    OPTION_COUNT
};

/// @brief The widths of the buttons that are next to each other, from OPTION_RESULTS on.
static const u8 sButtonWidths[] = { 54, 46, 50, 64 };

// The selected option, and the selected and the first visible result.
static u32 sOptionCursor;
static u32 sResultCursor;
static u32 sResultTop;

/// @brief The progress that was last drawn.
static u32 sProgressPercent;

bool searchView_save(void)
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

bool searchView_isLocked(u32 address)
{
    int myCheat = myCheats_find(address);
    return cheatSearch_findLock(&gSearch, address) >= 0 || (myCheat >= 0 && myCheats_isEnabled(myCheat));
}

static bool canListResults(void)
{
    return gSearch.valueSize != 0 && gSearch.resultCount != 0 && gSearch.resultCount <= CHEAT_SEARCH_MAX_LISTED;
}

/// @brief Returns whether an option can be used at the moment. The cursor skips the others.
static bool isOptionEnabled(u32 option)
{
    bool started = gSearch.valueSize != 0;
    switch (option)
    {
        case OPTION_COMPARE:    return true;
        case OPTION_VALUE:      return cheatSearch_usesValue(gSearch.settingCompare);
        case OPTION_SIZE:       return !started;
        case OPTION_SEARCH:     return !started || gSearch.resultCount != 0;
        case OPTION_RESULTS:    return canListResults();
        case OPTION_UNDO:       return gSearch.canUndo;
        case OPTION_NEW:        return started;
        default:                return gSearch.lockCount != 0;
    }
}

/// @brief Selects the option for the next step: the results if they can be shown, otherwise what to search for.
static void selectNextStep(void)
{
    if (canListResults())
        sOptionCursor = OPTION_RESULTS;
    else if (gSearch.valueSize != 0 && gSearch.resultCount == 0)
        sOptionCursor = gSearch.canUndo ? OPTION_UNDO : OPTION_NEW;
    else
        sOptionCursor = isOptionEnabled(OPTION_VALUE) ? OPTION_VALUE : OPTION_COMPARE;
}

u32 searchView_readValue(u32 address)
{
    return cheatSearch_readValue((const u8*)CHEAT_SEARCH_MEMORY_START, address - CHEAT_SEARCH_MEMORY_START,
        gSearch.valueSize);
}

// ---- Drawing ----

/// @brief Returns the top of the box of an option.
static int getOptionY(u32 option)
{
    if (option < OPTION_SEARCH)
        return FIELD_FIRST_Y + option * FIELD_ROW_HEIGHT;
    return option == OPTION_SEARCH ? SEARCH_BUTTON_Y : BUTTON_ROW_Y;
}

/// @brief Returns the left end of one of the buttons that are next to each other.
static u32 getButtonX(u32 option)
{
    u32 x = OPTION_X - 4;
    while (option-- > OPTION_RESULTS)
        x += sButtonWidths[option - OPTION_RESULTS] + BUTTON_GAP;
    return x;
}

static const char* getCompareName(u32 compare)
{
    switch (compare)
    {
        case CHEAT_SEARCH_UNKNOWN:      return "Unknown value";
        case CHEAT_SEARCH_EQUAL:        return "Exact value";
        case CHEAT_SEARCH_CHANGED:      return "Changed";
        case CHEAT_SEARCH_UNCHANGED:    return "Unchanged";
        case CHEAT_SEARCH_INCREASED:    return "Increased";
        default:                        return "Decreased";
    }
}

/// @brief Returns the given row of the instructions for the selected option or for the next step.
static const char* getHint(u32 row)
{
    bool first = row == 0;
    if (sOptionCursor == OPTION_UNLOCK)
        return first ? "Lets the game change the values again" : "that you have locked.";
    if (sOptionCursor == OPTION_UNDO && (gSearch.valueSize == 0 || gSearch.resultCount != 0))
        return first ? "Goes back to the results before the last" : "search. Only one step can be undone.";
    if (gSearch.valueSize == 0)
    {
        switch (sOptionCursor)
        {
            case OPTION_COMPARE:
                if (gSearch.settingCompare == CHEAT_SEARCH_UNKNOWN)
                    return first ? "For a value that the game does not" : "show as a number, such as a health bar.";
                return first ? "For a number that you see in the game," : "such as your money.";
            case OPTION_VALUE:
                return first ? "Enter the number that you see in the" : "game right now.";
            case OPTION_SIZE:
                return first ? "Try another size if a search does not" : "find the value.";
            default:
                return first ? "Then let the value change in the game" : "and search again.";
        }
    }
    if (sOptionCursor == OPTION_NEW && gSearch.resultCount != 0)
        return first ? "Forgets the results and starts again" : "from the beginning.";
    if (gSearch.resultCount == 0)
    {
        if (gSearch.canUndo)
            return first ? "Undo the last search, or choose Reset" : "to start a new one.";
        return first ? "Choose Reset to start a new search." : "";
    }
    if (canListResults())
        return first ? "Open the results to change, lock or" : "save a value.";
    return first ? "Let the value change in the game, then" : "search again until few are left.";
}

static void putOptionKeys(text_row_t* row)
{
    const char* keys = KEY_ICON_A "Select";
    if (numberEditor_isOpen())
        keys = KEY_ICON_A "OK";
    else if (sOptionCursor < OPTION_SEARCH)
        keys = KEY_ICON_A "Change";
    u32 x = menuLayout_putMainKeys(row, keys);
    if (numberEditor_isOpen())
        menuLayout_putDigitKeys(row, x);
}

void searchView_putKeys(text_row_t* row)
{
    if (gScreen == SCREEN_SEARCH_RESULTS)
        menuLayout_putMainKeys(row, KEY_ICON_A "Select");
    else
        putOptionKeys(row);
}

/// @brief Returns the top of the box of the given result, which must be visible.
static int getResultY(u32 entry)
{
    return RESULT_FIRST_Y + (entry - sResultTop) * BOX_HEIGHT;
}

void searchView_drawSelection(void)
{
    if (gScreen == SCREEN_SEARCH_RESULTS)
    {
        menuUi_setBox(RESULT_BOX_X, RESULT_BOX_WIDTH, getResultY(sResultCursor));
        // The thumb moves next to the rows with the results.
        u32 range = RESULT_VISIBLE_ROWS * BOX_HEIGHT - THUMB_HEIGHT;
        bool scrolls = gSearch.resultCount > RESULT_VISIBLE_ROWS;
        menuUi_setThumb(scrolls,
            scrolls ? RESULT_FIRST_Y + divide(range * sResultTop, gSearch.resultCount - RESULT_VISIBLE_ROWS) : 0);
        return;
    }
    menuUi_setThumb(false, 0);
    int y = getOptionY(sOptionCursor);
    if (sOptionCursor < OPTION_SEARCH)
        menuUi_setBox(FIELD_X, FIELD_WIDTH, y);
    else if (sOptionCursor == OPTION_SEARCH)
        menuUi_setBox(OPTION_X - 4, OPTION_WIDTH, y);
    else
        menuUi_setBox(getButtonX(sOptionCursor), sButtonWidths[sOptionCursor - OPTION_RESULTS], y);
}

/// @brief Formats a number with a comma after every three digits.
static void formatLargeNumber(char* dst, u32 value)
{
    char digits[MAX_DIGITS + 1];
    u32 length = menuText_formatNumber(digits, value);
    u32 left = length;
    for (u32 i = 0; i < length; i++, left--)
    {
        if (i != 0 && (left == 3 || left == 6 || left == 9))
            *dst++ = ',';
        *dst++ = digits[i];
    }
    *dst = 0;
}

/// @brief Draws how many results the search has and whether they can be shown.
static void drawCount(void)
{
    text_row_t row;
    menuUi_beginRow(&row, COUNT_TEXT_Y, false);
    if (gSearch.valueSize == 0)
    {
        menuUi_putText(&row, OPTION_X, "Find a value in the game", CONTENT_RIGHT, COLOR_WHITE);
    }
    else
    {
        u32 count = gSearch.resultCount;
        char number[MAX_DIGITS + 4];
        formatLargeNumber(number, count);
        bool listed = canListResults();
        u32 color = listed ? COLOR_GREEN : (count == 0 ? COLOR_YELLOW : COLOR_WHITE);
        u32 x = menuUi_putLargeNumber(&row, OPTION_X, number, color);
        menuUi_putText(&row, x + 4, count == 1 ? "result" : "results", CONTENT_RIGHT, COLOR_TEXT);
        if (!listed && count != 0)
            menuUi_putTextRight(&row, SCREEN_WIDTH - OPTION_X, "Too many to show", COLOR_DIM);
    }
    menuUi_endRow(&row);
}

/// @brief Draws a field: its name and its value in a box, between arrows if Left and Right change it.
static void drawField(u32 option)
{
    bool selected = option == sOptionCursor;
    bool enabled = isOptionEnabled(option);
    const char* label = "Value";
    char number[MAX_DIGITS + 1];
    const char* value = "-";
    if (option == OPTION_COMPARE)
    {
        label = "Look for";
        value = getCompareName(gSearch.settingCompare);
    }
    else if (option == OPTION_SIZE)
    {
        label = "Size";
        value = menuText_getSizeName(getSearchSize());
    }
    else if (enabled)
    {
        menuText_formatNumber(number, gSearch.settingValue);
        value = number;
    }

    text_row_t row;
    menuUi_beginRow(&row, getOptionY(option) + BOX_TEXT_OFFSET, false);
    menuUi_putText(&row, OPTION_X, label, FIELD_X, enabled ? (selected ? COLOR_WHITE : COLOR_TEXT) : COLOR_DISABLED);
    row.onBar = selected;
    if (selected && numberEditor_isOpen())
        numberEditor_put(&row, FIELD_X + ((FIELD_WIDTH - numberEditor_getWidth()) >> 1));
    else
        menuLayout_putBoxText(&row, FIELD_X, FIELD_WIDTH, value, enabled ? COLOR_CYAN : COLOR_DISABLED);
    if (option != OPTION_VALUE && enabled)
    {
        menuUi_putText(&row, FIELD_X + 5, SYMBOL_LEFT, SCREEN_WIDTH, COLOR_DIM);
        menuUi_putTextRight(&row, FIELD_X + FIELD_WIDTH - 5, SYMBOL_RIGHT, COLOR_DIM);
    }
    // A field that cannot be changed has no box.
    if (!selected && enabled)
        menuUi_putBox(&row, FIELD_X, FIELD_WIDTH, false);
    menuUi_endRow(&row);
}

/// @brief Draws the button that searches, and the other buttons below it.
static void drawButtons(void)
{
    text_row_t row;
    menuUi_beginRow(&row, SEARCH_BUTTON_Y + BOX_TEXT_OFFSET, false);
    menuLayout_putButton(&row, OPTION_X - 4, OPTION_WIDTH, gSearch.valueSize != 0 ? "Search again" : "Search",
        sOptionCursor == OPTION_SEARCH, isOptionEnabled(OPTION_SEARCH));
    menuUi_endRow(&row);

    static const char sUnlock[] = "Unlock ";
    char unlock[sizeof(sUnlock) + MAX_DIGITS];
    memcpy(unlock, sUnlock, sizeof(sUnlock));
    if (gSearch.lockCount != 0)
        menuText_formatNumber(&unlock[sizeof(sUnlock) - 1], gSearch.lockCount);
    else
        unlock[sizeof(sUnlock) - 2] = 0;
    menuUi_beginRow(&row, BUTTON_ROW_Y + BOX_TEXT_OFFSET, false);
    for (u32 option = OPTION_RESULTS; option < OPTION_COUNT; option++)
    {
        const char* text = unlock;
        if (option == OPTION_RESULTS)
            text = "Results";
        else if (option == OPTION_UNDO)
            text = "Undo";
        else if (option == OPTION_NEW)
            text = "Reset";
        menuLayout_putButton(&row, getButtonX(option), sButtonWidths[option - OPTION_RESULTS], text,
            option == sOptionCursor, isOptionEnabled(option));
    }
    menuUi_endRow(&row);
}

void searchView_drawOptions(void)
{
    drawCount();
    menuLayout_drawLine(COUNT_LINE_Y);
    for (u32 option = 0; option < OPTION_SEARCH; option++)
        drawField(option);
    drawButtons();
    for (u32 i = 0; i < HINT_ROWS; i++)
    {
        text_row_t row;
        menuUi_beginRow(&row, HINT_FIRST_Y + i * HINT_ROW_HEIGHT, false);
        menuUi_putText(&row, OPTION_X, getHint(i), SCREEN_WIDTH - 8, COLOR_TEXT);
        menuUi_endRow(&row);
    }
}

/// @brief Draws the given result: whether it keeps its value, its address, its current value, and the name of the cheat
///        of the user with this address.
static void drawResult(u32 entry)
{
    u32 address = gSearch.results[entry];
    bool selected = entry == sResultCursor;
    int myCheat = myCheats_find(address);
    bool locked = searchView_isLocked(address);
    text_row_t row;
    menuUi_beginRow(&row, getResultY(entry) + BOX_TEXT_OFFSET, selected);
    if (locked)
        menuUi_putText(&row, RESULT_LOCK_X, SYMBOL_LOCK, CONTENT_RIGHT, COLOR_GREEN);
    char text[MAX_DIGITS + 1];
    menuText_formatHex(text, address);
    menuUi_putDigits(&row, RESULT_ADDRESS_X, text, HEX_DIGIT_WIDTH, COLOR_DIM);
    u32 length = menuText_formatNumber(text, searchView_readValue(address));
    menuUi_putDigits(&row, RESULT_VALUE_RIGHT - length * DIGIT_WIDTH, text, DIGIT_WIDTH,
        locked ? COLOR_GREEN : COLOR_WHITE);
    if (myCheat >= 0)
        menuUi_putText(&row, RESULT_NAME_X, myCheats_get(myCheat)->name, RESULT_NAME_RIGHT,
            locked ? COLOR_GREEN : COLOR_TEXT);
    else if (locked)
        menuUi_putText(&row, RESULT_NAME_X, "Locked", RESULT_NAME_RIGHT, COLOR_GREEN);
    menuUi_endRow(&row);
}

void searchView_drawResults(void)
{
    text_row_t row;
    menuUi_beginRow(&row, RESULT_HEADER_TEXT_Y, false);
    menuUi_putText(&row, RESULT_ADDRESS_X, "Address", CONTENT_RIGHT, COLOR_DIM);
    menuUi_putTextRight(&row, RESULT_VALUE_RIGHT, "Value", COLOR_DIM);
    menuUi_putText(&row, RESULT_NAME_X, "Cheat", CONTENT_RIGHT, COLOR_DIM);
    menuUi_endRow(&row);
    for (u32 i = sResultTop; i < sResultTop + RESULT_VISIBLE_ROWS && i < gSearch.resultCount; i++)
        drawResult(i);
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
    selectNextStep();
}

/// @brief Returns to the options. The settings are saved for the next time.
static void closeSearch(void)
{
    optionsView_open();
    numberEditor_close();
    searchView_save();
}

/// @brief Selects the next or the previous size of the values, before the first search.
static void changeSize(int direction)
{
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

/// @brief Restores the search before the last one.
static void undoSearch(void)
{
    if (!cheatSearch_undo(&gSearch))
    {
        menuFrame_showMessage("Error reading the SD card");
        return;
    }
    sOptionCursor = isOptionEnabled(OPTION_VALUE) ? OPTION_VALUE : OPTION_COMPARE;
    if (searchView_save())
        menuFrame_showMessage("Last step undone");
}

static void runSearch(void)
{
    startSearchProgress();
    u32 menuStart = gResident->menuAddress;
    u32 menuEnd = menuStart + gResident->imageSectors * CHEAT_MENU_SECTOR_SIZE;
    u32 bufferSectors;
    u32* bits = (u32*)cheatData_getCacheMemory(&bufferSectors);
    bool ok = cheatSearch_run(&gSearch, (const u8*)CHEAT_SEARCH_MEMORY_START, gResident->searchMemorySize, menuStart,
        menuEnd, bits, searchFile_getSectorCount());
    // After a search for every value, the next search compares with the previous values.
    if (!cheatSearch_isCompareAllowed(&gSearch, gSearch.settingCompare))
        gSearch.settingCompare = CHEAT_SEARCH_CHANGED;
    if (!ok || !cheatSearch_save(&gSearch))
    {
        menuFrame_showMessage("Error accessing the SD card");
        return;
    }
    selectNextStep();
}

static void openResults(void)
{
    gScreen = SCREEN_SEARCH_RESULTS;
    sResultCursor = 0;
    sResultTop = 0;
}

/// @brief Selects the next option that can be used above or below the selected one. The buttons next to each other are
///        one row.
static void moveVertically(bool down)
{
    u32 option = sOptionCursor;
    if (!down && option > OPTION_RESULTS)
        option = OPTION_RESULTS;
    if (down && option >= OPTION_RESULTS)
        option = OPTION_COUNT - 1;
    do
    {
        if (down)
            option = option + 1 == OPTION_COUNT ? 0 : option + 1;
        else
            option = option == 0 ? OPTION_COUNT - 1 : option - 1;
    } while (!isOptionEnabled(option));
    // From above and from below, the first button that can be used is selected.
    if (option > OPTION_RESULTS)
        for (option = OPTION_RESULTS; !isOptionEnabled(option); option++);
    sOptionCursor = option;
}

/// @brief Selects the next button that can be used at the left or at the right, if there is one.
static void moveHorizontally(int direction)
{
    for (u32 option = sOptionCursor + direction; option >= OPTION_RESULTS && option < OPTION_COUNT; option += direction)
    {
        if (isOptionEnabled(option))
        {
            sOptionCursor = option;
            return;
        }
    }
}

void searchView_handleOptionKeys(u32 keys, u32 pressed)
{
    if (numberEditor_isOpen())
    {
        if (numberEditor_handleKeys(keys, pressed) == NUMBER_EDITOR_CONFIRMED)
            gSearch.settingValue = numberEditor_getValue(getSearchSize());
        return;
    }
    if (pressed & KEY_B)
    {
        closeSearch();
        return;
    }

    u32 directions = menuKeys_repeatDirections(keys, pressed);
    if (directions & KEY_UP)
        moveVertically(false);
    else if (directions & KEY_DOWN)
        moveVertically(true);
    else if (directions & (KEY_LEFT | KEY_RIGHT))
    {
        int direction = (directions & KEY_RIGHT) ? 1 : -1;
        if (sOptionCursor == OPTION_SIZE)
            changeSize(direction);
        else if (sOptionCursor == OPTION_COMPARE)
            changeCompare(direction);
        else if (sOptionCursor >= OPTION_RESULTS)
            moveHorizontally(direction);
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
            numberEditor_start(gSearch.settingValue, getSearchSize());
            break;
        case OPTION_SEARCH:
            runSearch();
            break;
        case OPTION_RESULTS:
            openResults();
            break;
        case OPTION_UNDO:
            undoSearch();
            break;
        case OPTION_NEW:
            cheatSearch_reset(&gSearch);
            selectNextStep();
            if (searchView_save())
                menuFrame_showMessage("New search");
            break;
        default:
            gSearch.lockCount = 0;
            gCheatsChanged = true;
            selectNextStep();
            if (searchView_save())
                menuFrame_showMessage("All values unlocked");
            break;
    }
}

// ---- Results ----

/// @brief Selects the given result, limited to the results, and scrolls the results to show it.
static void setResultCursor(int cursor)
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

void searchView_handleResultKeys(u32 keys, u32 pressed)
{
    if (pressed & KEY_B)
    {
        gScreen = SCREEN_SEARCH_OPTIONS;
        return;
    }
    if (pressed & KEY_A)
    {
        resultView_open(gSearch.results[sResultCursor]);
        return;
    }

    u32 directions = menuKeys_repeatDirections(keys, pressed);
    int count = gSearch.resultCount;
    if (directions & KEY_LEFT)
        setResultCursor((int)sResultCursor - RESULT_VISIBLE_ROWS);
    else if (directions & KEY_RIGHT)
        setResultCursor((int)sResultCursor + RESULT_VISIBLE_ROWS);
    else if (directions & KEY_UP)
        setResultCursor(sResultCursor == 0 ? count - 1 : (int)sResultCursor - 1);
    else if (directions & KEY_DOWN)
        setResultCursor((int)sResultCursor + 1 == count ? 0 : (int)sResultCursor + 1);
}
