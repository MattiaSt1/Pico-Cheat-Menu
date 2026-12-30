#include "resultView.h"
#include "cheatListView.h"
#include "menuFrame.h"
#include "menuKeys.h"
#include "menuLayout.h"
#include "myCheats.h"
#include "nameEditor.h"
#include "numberEditor.h"
#include "searchFile.h"
#include "searchView.h"

// The address with the state of the result, a line, the field with the value, two buttons, another line and two rows
// with an explanation. The positions of the field and of the buttons are those of their boxes.
#define LABEL_X                 16
#define FIELD_X                 72
#define BUTTON_X                12
#define BUTTON_WIDTH            (SCREEN_WIDTH - 2 * BUTTON_X)
#define FIELD_WIDTH             (BUTTON_X + BUTTON_WIDTH - FIELD_X)
#define FIELD_TEXT_X            (FIELD_X + 6)
#define ADDRESS_TEXT_Y          33
#define ADDRESS_LINE_Y          46
#define OPTION_FIRST_Y          55
#define OPTION_ROW_HEIGHT       20
#define HINT_LINE_Y             122
#define HINT_ROWS               2
#define HINT_FIRST_Y            133
#define HINT_ROW_HEIGHT         13

/// @brief The options from the top.
enum
{
    OPTION_VALUE,
    OPTION_LOCK,
    OPTION_SAVE,
    OPTION_COUNT
};

static u32 sAddress;
static u32 sCursor;

void resultView_open(u32 address)
{
    gScreen = SCREEN_RESULT;
    sAddress = address;
    sCursor = OPTION_VALUE;
}

// ---- Actions ----

/// @brief Writes a value to the result in the memory of the game. The cheat engine on the ARM7 does not see the data
///        cache of the ARM9.
static void writeGameValue(u32 value, u32 size)
{
    if (size == 1)
        *(vu8*)sAddress = value;
    else if (size == 2)
        *(vu16*)sAddress = value;
    else
        *(vu32*)sAddress = value;
    cheatmenu_cleanDataCache((const void*)sAddress, size);
}

/// @brief Starts to save the result as a cheat of the user, with its name.
static void startSaving(void)
{
    if (!myCheats_isAvailable())
        menuFrame_showMessage("Cheats can't be saved");
    else if (myCheats_find(sAddress) >= 0)
        menuFrame_showMessage("Already in \"My cheats\"");
    else if (myCheats_getCount() == MY_CHEATS_MAX)
        menuFrame_showMessage("\"My cheats\" is full");
    else
        nameEditor_start("", myCheats_getCount() + 1);
}

/// @brief Saves the result as a cheat of the user with the edited name and its current value. If it is locked, the
///        cheat takes the place of the lock and is on.
static void saveCheat(void)
{
    int lock = cheatSearch_findLock(&gSearch, sAddress);
    u32 value = lock >= 0 ? gSearch.locks[lock].value : searchView_readValue(sAddress);
    myCheats_add(nameEditor_getName(), sAddress, value, gSearch.valueSize, lock >= 0);
    if (!myCheats_save())
    {
        myCheats_remove(myCheats_getCount() - 1);
        menuFrame_showMessage("Error writing to the SD card");
        return;
    }
    cheatListView_updateMyCheats();
    menuFrame_showMessage("Saved in \"My cheats\"");
    if (lock >= 0)
    {
        cheatSearch_unlock(&gSearch, sAddress);
        gCheatsChanged = true;
        searchView_save();
    }
}

/// @brief Locks the result with its current value, or unlocks it. A result that is a cheat of the user is turned on or
///        off instead. The cheats are updated when the menu is closed.
static void toggleLock(void)
{
    int myCheat = myCheats_find(sAddress);
    if (myCheat >= 0)
    {
        bool enabled = !myCheats_isEnabled(myCheat);
        myCheats_setEnabled(myCheat, enabled);
        cheatListView_updateMyCheats();
        gCheatsChanged = true;
        menuFrame_showMessage(enabled ? "Cheat on" : "Cheat off");
        return;
    }
    const char* message = "Value unlocked";
    if (cheatSearch_findLock(&gSearch, sAddress) >= 0)
    {
        cheatSearch_unlock(&gSearch, sAddress);
    }
    else if (cheatSearch_lock(&gSearch, sAddress, searchView_readValue(sAddress), gSearch.valueSize))
    {
        message = "Value locked";
    }
    else
    {
        menuFrame_showMessage("Too many locked values");
        return;
    }
    gCheatsChanged = true;
    if (searchView_save())
        menuFrame_showMessage(message);
}

/// @brief Writes the edited number to the game. A lock, or a cheat of the user that is on, keeps the new value.
static void changeValue(void)
{
    u32 size = gSearch.valueSize;
    u32 value = numberEditor_getValue(size);
    writeGameValue(value, size);
    if (cheatSearch_findLock(&gSearch, sAddress) >= 0)
    {
        cheatSearch_lock(&gSearch, sAddress, value, size);
        gCheatsChanged = true;
        if (!searchView_save())
            return;
    }
    int myCheat = myCheats_find(sAddress);
    if (myCheat >= 0 && myCheats_isEnabled(myCheat))
    {
        myCheats_setValue(myCheat, value);
        gCheatsChanged = true;
        if (!myCheats_save())
        {
            menuFrame_showMessage("Error writing to the SD card");
            return;
        }
    }
    menuFrame_showMessage("Value changed");
}

void resultView_handleKeys(u32 keys, u32 pressed)
{
    if (nameEditor_isOpen())
    {
        if (nameEditor_handleKeys(keys, pressed) == NAME_EDITOR_CONFIRMED)
            saveCheat();
        return;
    }
    if (numberEditor_isOpen())
    {
        if (numberEditor_handleKeys(keys, pressed) == NUMBER_EDITOR_CONFIRMED)
            changeValue();
        return;
    }
    if (pressed & KEY_B)
    {
        gScreen = SCREEN_SEARCH_RESULTS;
        return;
    }
    u32 directions = menuKeys_repeatDirections(keys, pressed);
    if (directions & KEY_UP)
        sCursor = sCursor == 0 ? OPTION_COUNT - 1 : sCursor - 1;
    else if (directions & KEY_DOWN)
        sCursor = sCursor + 1 == OPTION_COUNT ? 0 : sCursor + 1;
    if (!(pressed & KEY_A))
        return;
    if (sCursor == OPTION_VALUE)
        numberEditor_start(searchView_readValue(sAddress), gSearch.valueSize);
    else if (sCursor == OPTION_LOCK)
        toggleLock();
    else
        startSaving();
}

// ---- Drawing ----

/// @brief Returns the given row of the explanation of the selected option.
static const char* getHint(u32 row)
{
    bool first = row == 0;
    bool saved = myCheats_find(sAddress) >= 0;
    if (sCursor == OPTION_VALUE)
        return first ? "Gives the game another number. The" : "game can still change it.";
    if (sCursor == OPTION_SAVE)
    {
        if (saved)
            return first ? "This cheat is in the folder \"My cheats\"" : "of the list, where you can edit it.";
        return first ? "Gives it a name and adds it to your list" : "of cheats, to use it again later.";
    }
    if (searchView_isLocked(sAddress))
        return first ? "Lets the game change the value again." : "";
    if (saved)
        return first ? "Keeps the value that is saved with the" : "cheat.";
    return first ? "The game can no longer change it, until" : "you restart the game.";
}

void resultView_putKeys(text_row_t* row)
{
    const char* keys = KEY_ICON_A "Select";
    if (numberEditor_isOpen())
        keys = KEY_ICON_A "OK";
    else if (sCursor == OPTION_VALUE)
        keys = KEY_ICON_A "Change";
    u32 x = menuLayout_putMainKeys(row, keys);
    if (numberEditor_isOpen())
        menuLayout_putDigitKeys(row, x);
}

void resultView_drawSelection(void)
{
    int y = OPTION_FIRST_Y + sCursor * OPTION_ROW_HEIGHT;
    if (sCursor == OPTION_VALUE)
        menuUi_setBox(FIELD_X, FIELD_WIDTH, y);
    else
        menuUi_setBox(BUTTON_X, BUTTON_WIDTH, y);
    menuUi_setThumb(false, 0);
}

/// @brief Draws the address, and what keeps the value: the name of the cheat of the user, or a lock.
static void drawAddress(int myCheat, bool locked)
{
    char text[MAX_DIGITS + 1];
    text_row_t row;
    menuUi_beginRow(&row, ADDRESS_TEXT_Y, false);
    menuUi_putText(&row, LABEL_X, "Address", FIELD_X, COLOR_DIM);
    menuText_formatHex(text, sAddress);
    menuUi_putDigits(&row, FIELD_TEXT_X, text, HEX_DIGIT_WIDTH, COLOR_TEXT);
    u32 x = FIELD_TEXT_X + 9 * HEX_DIGIT_WIDTH;
    if (myCheat >= 0)
        menuUi_putText(&row, x, myCheats_get(myCheat)->name, CONTENT_RIGHT, locked ? COLOR_GREEN : COLOR_TEXT);
    else if (locked)
        menuUi_putText(&row, x, "Locked", CONTENT_RIGHT, COLOR_GREEN);
    menuUi_endRow(&row);
}

static void drawValue(bool locked)
{
    bool selected = sCursor == OPTION_VALUE;
    text_row_t row;
    menuUi_beginRow(&row, OPTION_FIRST_Y + BOX_TEXT_OFFSET, false);
    menuUi_putText(&row, LABEL_X, "Value", FIELD_X, selected ? COLOR_WHITE : COLOR_TEXT);
    row.onBar = selected;
    if (numberEditor_isOpen())
    {
        numberEditor_put(&row, FIELD_TEXT_X);
    }
    else
    {
        char number[MAX_DIGITS + 1];
        menuText_formatNumber(number, searchView_readValue(sAddress));
        menuUi_putText(&row, FIELD_TEXT_X, number, FIELD_X + FIELD_WIDTH, locked ? COLOR_GREEN : COLOR_CYAN);
    }
    if (!selected)
        menuUi_putBox(&row, FIELD_X, FIELD_WIDTH, false);
    menuUi_endRow(&row);
}

static void drawButton(u32 option, const char* text, bool enabled)
{
    text_row_t row;
    menuUi_beginRow(&row, OPTION_FIRST_Y + option * OPTION_ROW_HEIGHT + BOX_TEXT_OFFSET, false);
    menuLayout_putButton(&row, BUTTON_X, BUTTON_WIDTH, text, option == sCursor, enabled);
    menuUi_endRow(&row);
}

void resultView_draw(void)
{
    int myCheat = myCheats_find(sAddress);
    bool saved = myCheat >= 0;
    bool locked = searchView_isLocked(sAddress);
    drawAddress(myCheat, locked);
    menuLayout_drawLine(ADDRESS_LINE_Y);
    drawValue(locked);
    if (saved)
        drawButton(OPTION_LOCK, locked ? "Turn this cheat off" : "Turn this cheat on", true);
    else
        drawButton(OPTION_LOCK, locked ? "Unlock this value" : "Lock this value", true);
    drawButton(OPTION_SAVE, saved ? "Saved in \"My cheats\"" : "Save as a cheat", !saved);
    menuLayout_drawLine(HINT_LINE_Y);
    for (u32 i = 0; i < HINT_ROWS; i++)
    {
        text_row_t row;
        menuUi_beginRow(&row, HINT_FIRST_Y + i * HINT_ROW_HEIGHT, false);
        menuUi_putText(&row, LABEL_X, getHint(i), SCREEN_WIDTH - 8, COLOR_TEXT);
        menuUi_endRow(&row);
    }
}
