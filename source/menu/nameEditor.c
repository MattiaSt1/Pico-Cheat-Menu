#include "nameEditor.h"
#include "menuKeys.h"
#include "menuLayout.h"
#include "MyCheatDefinitions.h"

// ---- Layout ----

// The name, and below it a keyboard. The positions are those of the boxes.
#define NAME_BOX_X              14
#define NAME_BOX_WIDTH          228
#define NAME_BOX_Y              36
#define NAME_X                  (NAME_BOX_X + 6)
#define KEYBOARD_X              NAME_BOX_X
#define KEYBOARD_WIDTH          NAME_BOX_WIDTH
#define KEYBOARD_Y              65
#define KEY_ROW_HEIGHT          18
#define KEY_WIDTH               21
#define KEY_DISTANCE            23
#define SIDE_KEY_WIDTH          BOX_SMALL_WIDTH // Shift and Del
#define PAGE_KEY_WIDTH          42
#define END_KEY_WIDTH           44 // Exit and Save
#define KEY_GAP                 (KEY_DISTANCE - KEY_WIDTH)

/// @brief The rows of the keyboard. The first ones have the characters; the last one of them also has a key at each
///        side.
enum
{
    ROW_SIDE_KEYS = 3,
    CHARACTER_ROW_COUNT,
    ROW_BOTTOM = CHARACTER_ROW_COUNT,
    ROW_COUNT
};

/// @brief The keys of the last row.
enum
{
    BOTTOM_KEY_PAGE,
    BOTTOM_KEY_SPACE,
    BOTTOM_KEY_EXIT,
    BOTTOM_KEY_SAVE,
    BOTTOM_KEY_COUNT
};

#define MAX_ROW_CHARACTERS      10

/// @brief The characters of the keyboard, with small letters and with symbols.
static const char sCharacters[2][CHARACTER_ROW_COUNT][MAX_ROW_CHARACTERS + 1] =
{
    { "1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm" },
    { "1234567890", "!?+-*/=%&#", "()[]<>:;_", ".,'\"@$~" }
};

/// @brief The place of a key and what it does.
typedef struct
{
    u32 x;
    u32 width;
    char character; // 0 for the other keys
} keyboard_key_t;

// ---- State ----

static bool sOpen;
static char sName[MY_CHEAT_NAME_LENGTH + 1];
static u32 sLength;
/// @brief The name that an empty one becomes.
static char sDefaultName[MY_CHEAT_NAME_LENGTH + 1];
// The selected key, and the position that Up and Down keep when the keys of the rows have different widths.
static u32 sRow;
static u32 sKey;
static u32 sCursorX;
static bool sSymbols;
static bool sShift;
/// @brief Whether the next letter turns off sShift, which is on at the start of a name.
static bool sShiftOnce;

// ---- Keyboard ----

static u32 getKeyCount(u32 row)
{
    if (row == ROW_BOTTOM)
        return BOTTOM_KEY_COUNT;
    return stringLength(sCharacters[sSymbols][row]) + (row == ROW_SIDE_KEYS ? 2 : 0);
}

static bool isShiftKey(u32 row, u32 key)
{
    return row == ROW_SIDE_KEYS && key == 0;
}

static keyboard_key_t getKey(u32 row, u32 index)
{
    const u32 right = KEYBOARD_X + KEYBOARD_WIDTH;
    keyboard_key_t key = { KEYBOARD_X, KEY_WIDTH, 0 };
    if (row == ROW_BOTTOM)
    {
        key.width = PAGE_KEY_WIDTH;
        if (index == BOTTOM_KEY_SPACE)
        {
            key.x += PAGE_KEY_WIDTH + KEY_GAP;
            key.width = KEYBOARD_WIDTH - PAGE_KEY_WIDTH - 2 * END_KEY_WIDTH - 3 * KEY_GAP;
            key.character = ' ';
        }
        else if (index != BOTTOM_KEY_PAGE)
        {
            key.x = right - END_KEY_WIDTH;
            if (index == BOTTOM_KEY_EXIT)
                key.x -= END_KEY_WIDTH + KEY_GAP;
            key.width = END_KEY_WIDTH;
        }
        return key;
    }
    u32 count = getKeyCount(row);
    if (row == ROW_SIDE_KEYS)
    {
        if (index == 0 || index == count - 1)
        {
            key.width = SIDE_KEY_WIDTH;
            if (index != 0)
                key.x = right - SIDE_KEY_WIDTH;
            return key;
        }
        count -= 2;
        index--;
    }
    // The characters are in the middle of the row.
    key.x += ((KEYBOARD_WIDTH + KEY_GAP - count * KEY_DISTANCE) >> 1) + index * KEY_DISTANCE;
    key.character = sCharacters[sSymbols][row][index];
    if (sShift && key.character >= 'a' && key.character <= 'z')
        key.character -= 'a' - 'A';
    return key;
}

static u32 getKeyCenter(u32 row, u32 index)
{
    keyboard_key_t key = getKey(row, index);
    return key.x + (key.width >> 1);
}

/// @brief Selects the key of the given row that is the nearest one to sCursorX.
static void selectRow(u32 row)
{
    u32 best = SCREEN_WIDTH;
    sRow = row;
    for (u32 i = 0; i < getKeyCount(row); i++)
    {
        int distance = (int)getKeyCenter(row, i) - (int)sCursorX;
        if (distance < 0)
            distance = -distance;
        if ((u32)distance < best)
        {
            best = distance;
            sKey = i;
        }
    }
}

/// @brief Makes the first letter of a name a capital one.
static void startShift(void)
{
    sShift = true;
    sShiftOnce = true;
}

// ---- Editing ----

void nameEditor_start(const char* name, u32 defaultNumber)
{
    static const char sPrefix[] = "Cheat ";
    sOpen = true;
    sLength = stringLength(name);
    memcpy(sName, name, sLength + 1);
    memcpy(sDefaultName, sPrefix, sizeof(sPrefix) - 1);
    menuText_formatNumber(&sDefaultName[sizeof(sPrefix) - 1], defaultNumber);
    sSymbols = false;
    sShift = false;
    if (sLength == 0)
        startShift();
    // The first letter.
    sRow = 1;
    sKey = 0;
    sCursorX = getKeyCenter(sRow, sKey);
}

bool nameEditor_isOpen(void)
{
    return sOpen;
}

const char* nameEditor_getName(void)
{
    return sName;
}

static void type(char c)
{
    if (sLength == MY_CHEAT_NAME_LENGTH)
        return;
    sName[sLength++] = c;
    sName[sLength] = 0;
    if (sShiftOnce)
        sShift = false;
    sShiftOnce = false;
}

/// @brief Removes the last character. There must be one.
static void deleteCharacter(void)
{
    sName[--sLength] = 0;
    if (sLength == 0)
        startShift();
}

/// @brief Closes the editor with the edited name.
static u32 confirm(void)
{
    while (sLength != 0 && sName[sLength - 1] == ' ')
        deleteCharacter();
    if (sLength == 0)
        memcpy(sName, sDefaultName, sizeof(sName));
    sOpen = false;
    return NAME_EDITOR_CONFIRMED;
}

/// @brief Closes the editor without the edited name.
static u32 cancel(void)
{
    sOpen = false;
    return NAME_EDITOR_CANCELLED;
}

/// @brief Uses the selected key. Returns what nameEditor_handleKeys returns.
static u32 pressKey(void)
{
    char character = getKey(sRow, sKey).character;
    if (character == ' ')
    {
        // A name does not start with a space.
        if (sLength != 0)
            type(character);
    }
    else if (character != 0)
    {
        type(character);
    }
    else if (sRow == ROW_BOTTOM)
    {
        if (sKey == BOTTOM_KEY_SAVE)
            return confirm();
        if (sKey == BOTTOM_KEY_EXIT)
            return cancel();
        sSymbols = !sSymbols;
    }
    else if (isShiftKey(sRow, sKey))
    {
        sShift = !sShift;
        sShiftOnce = false;
    }
    else if (sLength != 0)
    {
        deleteCharacter();
    }
    return NAME_EDITOR_CONTINUE;
}

u32 nameEditor_handleKeys(u32 keys, u32 pressed)
{
    if (pressed & KEY_B)
        return cancel();
    u32 directions = menuKeys_repeatDirections(keys, pressed);
    u32 count = getKeyCount(sRow);
    if (directions & KEY_LEFT)
        sKey = sKey == 0 ? count - 1 : sKey - 1;
    else if (directions & KEY_RIGHT)
        sKey = sKey + 1 == count ? 0 : sKey + 1;
    else if (directions & KEY_UP)
        selectRow(sRow == 0 ? ROW_COUNT - 1 : sRow - 1);
    else if (directions & KEY_DOWN)
        selectRow(sRow + 1 == ROW_COUNT ? 0 : sRow + 1);
    if (directions & (KEY_LEFT | KEY_RIGHT))
        sCursorX = getKeyCenter(sRow, sKey);
    return (pressed & KEY_A) ? pressKey() : NAME_EDITOR_CONTINUE;
}

// ---- Drawing ----

void nameEditor_putKeys(text_row_t* row)
{
    menuLayout_putMainKeys(row, KEY_ICON_A "Type");
}

static int getRowY(u32 row)
{
    return KEYBOARD_Y + row * KEY_ROW_HEIGHT;
}

void nameEditor_drawSelection(void)
{
    keyboard_key_t key = getKey(sRow, sKey);
    menuUi_setBox(key.x, key.width, getRowY(sRow));
    menuUi_setThumb(false, 0);
}

void nameEditor_drawHeader(text_row_t* row)
{
    menuUi_putTitle(row, TITLE_CHEAT_NAME);
    menuLayout_putPosition(row, sLength, MY_CHEAT_NAME_LENGTH);
}

/// @brief Returns the text on a key without a character, or on the space bar.
static const char* getKeyLabel(u32 row, u32 key)
{
    if (row == ROW_BOTTOM)
    {
        switch (key)
        {
            case BOTTOM_KEY_PAGE:   return sSymbols ? "abc" : "#+=";
            case BOTTOM_KEY_SPACE:  return "Space";
            case BOTTOM_KEY_EXIT:   return "Exit";
            default:                return "Save";
        }
    }
    return isShiftKey(row, key) ? "Shift" : "Del";
}

static void drawKeyRow(u32 rowIndex)
{
    text_row_t row;
    menuUi_beginRow(&row, getRowY(rowIndex) + BOX_TEXT_OFFSET, false);
    for (u32 i = 0; i < getKeyCount(rowIndex); i++)
    {
        keyboard_key_t key = getKey(rowIndex, i);
        bool selected = rowIndex == sRow && i == sKey;
        char character[2] = { key.character, 0 };
        const char* label = key.character > ' ' ? character : getKeyLabel(rowIndex, i);
        if (!isShiftKey(rowIndex, i) || selected || sSymbols)
        {
            menuLayout_putButton(&row, key.x, key.width, label, selected, !isShiftKey(rowIndex, i) || !sSymbols);
            continue;
        }
        // The shift key shows whether it is on.
        menuLayout_putBoxText(&row, key.x, key.width, label, sShift ? COLOR_CYAN : COLOR_TEXT);
        menuUi_putBox(&row, key.x, key.width, false);
    }
    menuUi_endRow(&row);
}

void nameEditor_draw(void)
{
    text_row_t row;
    menuUi_beginRow(&row, NAME_BOX_Y + BOX_TEXT_OFFSET, false);
    if (sLength == 0)
    {
        menuUi_putText(&row, NAME_X, sDefaultName, CONTENT_RIGHT, COLOR_DISABLED);
    }
    else
    {
        u32 x = menuUi_putText(&row, NAME_X, sName, CONTENT_RIGHT, COLOR_WHITE);
        if (sLength < MY_CHEAT_NAME_LENGTH)
            menuUi_putText(&row, x, "_", CONTENT_RIGHT, COLOR_YELLOW);
    }
    menuUi_putBox(&row, NAME_BOX_X, NAME_BOX_WIDTH, false);
    menuUi_endRow(&row);
    for (u32 i = 0; i < ROW_COUNT; i++)
        drawKeyRow(i);
}
