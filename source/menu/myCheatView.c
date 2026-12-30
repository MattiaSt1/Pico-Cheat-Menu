#include "myCheatView.h"
#include "cheatListView.h"
#include "menuFrame.h"
#include "menuKeys.h"
#include "menuLayout.h"
#include "myCheats.h"
#include "nameEditor.h"
#include "numberEditor.h"

// The fields, a line, the facts that cannot be changed and the button that deletes the cheat. The positions of the
// fields and of the button are those of their boxes.
#define LABEL_X                 16
#define FIELD_X                 72
#define FIELD_WIDTH             (SCREEN_WIDTH - 12 - FIELD_X)
#define FIELD_TEXT_X            (FIELD_X + 6)
#define FIELD_FIRST_Y           32
#define FIELD_ROW_HEIGHT        17
#define LINE_Y                  68
#define FACT_FIRST_Y            84
#define FACT_ROW_HEIGHT         14
#define FACT_COUNT              3
#define DELETE_X                12
#define DELETE_WIDTH            (SCREEN_WIDTH - 2 * DELETE_X)
#define DELETE_Y                144

/// @brief The options from the top.
enum
{
    ROW_NAME,
    ROW_VALUE,
    ROW_DELETE,
    ROW_SELECTABLE_COUNT
};

static u32 sIndex;
static u32 sCursor;
/// @brief Whether the next press of A deletes the cheat.
static bool sDeleteConfirmed;

void myCheatView_open(u32 index)
{
    gScreen = SCREEN_MY_CHEAT;
    sIndex = index;
    sCursor = ROW_NAME;
    sDeleteConfirmed = false;
}

static void close(void)
{
    gScreen = SCREEN_LIST;
    cheatListView_updateMyCheats();
}

/// @brief Saves a change of the cheat. A cheat that is on is written to the cheat list when the menu is closed.
static void saveChange(const char* message)
{
    if (myCheats_isEnabled(sIndex))
        gCheatsChanged = true;
    menuFrame_showMessage(myCheats_save() ? message : "Error writing to the SD card");
}

static void deleteCheat(void)
{
    if (!sDeleteConfirmed)
    {
        sDeleteConfirmed = true;
        return;
    }
    if (myCheats_isEnabled(sIndex))
        gCheatsChanged = true;
    myCheats_remove(sIndex);
    menuFrame_showMessage(myCheats_save() ? "Cheat deleted" : "Error writing to the SD card");
    close();
}

void myCheatView_handleKeys(u32 keys, u32 pressed)
{
    const my_cheat_t* cheat = myCheats_get(sIndex);
    if (nameEditor_isOpen())
    {
        if (nameEditor_handleKeys(keys, pressed) == NAME_EDITOR_CONFIRMED)
        {
            myCheats_setName(sIndex, nameEditor_getName());
            saveChange("Name changed");
        }
        return;
    }
    if (numberEditor_isOpen())
    {
        if (numberEditor_handleKeys(keys, pressed) == NUMBER_EDITOR_CONFIRMED)
        {
            myCheats_setValue(sIndex, numberEditor_getValue(cheat->size));
            saveChange("Value changed");
        }
        return;
    }
    if (pressed & KEY_B)
    {
        close();
        return;
    }
    u32 directions = menuKeys_repeatDirections(keys, pressed);
    if (directions & (KEY_UP | KEY_DOWN))
    {
        if (directions & KEY_UP)
            sCursor = sCursor == 0 ? ROW_SELECTABLE_COUNT - 1 : sCursor - 1;
        else
            sCursor = sCursor + 1 == ROW_SELECTABLE_COUNT ? 0 : sCursor + 1;
        sDeleteConfirmed = false;
    }
    if (!(pressed & KEY_A))
        return;
    if (sCursor == ROW_DELETE)
    {
        deleteCheat();
        return;
    }
    if (sCursor == ROW_NAME)
        nameEditor_start(cheat->name, sIndex + 1);
    else
        numberEditor_start(cheat->value, cheat->size);
}

void myCheatView_putKeys(text_row_t* row)
{
    const char* keys = KEY_ICON_A "Change";
    if (numberEditor_isOpen())
        keys = KEY_ICON_A "OK";
    else if (sCursor == ROW_DELETE)
        keys = KEY_ICON_A "Select";
    u32 x = menuLayout_putMainKeys(row, keys);
    if (numberEditor_isOpen())
        menuLayout_putDigitKeys(row, x);
}

void myCheatView_drawSelection(void)
{
    if (sCursor == ROW_DELETE)
        menuUi_setBox(DELETE_X, DELETE_WIDTH, DELETE_Y);
    else
        menuUi_setBox(FIELD_X, FIELD_WIDTH, FIELD_FIRST_Y + sCursor * FIELD_ROW_HEIGHT);
    menuUi_setThumb(false, 0);
}

void myCheatView_drawHeader(text_row_t* row)
{
    menuUi_putTitle(row, TITLE_EDIT_CHEAT);
}

/// @brief Draws the name or the value of the cheat.
static void drawField(u32 field, const my_cheat_t* cheat)
{
    bool selected = field == sCursor;
    text_row_t row;
    menuUi_beginRow(&row, FIELD_FIRST_Y + field * FIELD_ROW_HEIGHT + BOX_TEXT_OFFSET, false);
    menuUi_putText(&row, LABEL_X, field == ROW_NAME ? "Name" : "Value", FIELD_X, selected ? COLOR_WHITE : COLOR_TEXT);
    row.onBar = selected;
    if (field == ROW_VALUE && numberEditor_isOpen())
    {
        numberEditor_put(&row, FIELD_TEXT_X);
    }
    else
    {
        char number[MAX_DIGITS + 1];
        menuText_formatNumber(number, cheat->value);
        menuUi_putText(&row, FIELD_TEXT_X, field == ROW_NAME ? cheat->name : number, FIELD_X + FIELD_WIDTH, COLOR_CYAN);
    }
    if (!selected)
        menuUi_putBox(&row, FIELD_X, FIELD_WIDTH, false);
    menuUi_endRow(&row);
}

/// @brief Draws one of the facts that cannot be changed.
static void drawFact(u32 fact, const my_cheat_t* cheat)
{
    const char* label;
    const char* value;
    char address[MAX_DIGITS + 1];
    switch (fact)
    {
        case 0:
            label = "Address";
            menuText_formatHex(address, cheat->address);
            value = address;
            break;
        case 1:
            label = "Size";
            value = menuText_getSizeName(cheat->size);
            break;
        default:
            label = "Works in";
            value = (cheat->flags & MY_CHEAT_DSI_MODE) ? "DSi mode" : "DS mode";
            break;
    }
    text_row_t row;
    menuUi_beginRow(&row, FACT_FIRST_Y + fact * FACT_ROW_HEIGHT, false);
    menuUi_putText(&row, LABEL_X, label, FIELD_TEXT_X, COLOR_DIM);
    menuUi_putText(&row, FIELD_TEXT_X, value, CONTENT_RIGHT, COLOR_TEXT);
    menuUi_endRow(&row);
}

void myCheatView_draw(void)
{
    const my_cheat_t* cheat = myCheats_get(sIndex);
    drawField(ROW_NAME, cheat);
    drawField(ROW_VALUE, cheat);
    menuLayout_drawLine(LINE_Y);
    for (u32 i = 0; i < FACT_COUNT; i++)
        drawFact(i, cheat);
    const char* text = sDeleteConfirmed ? "Press A again to delete" : "Delete this cheat";
    text_row_t row;
    menuUi_beginRow(&row, DELETE_Y + BOX_TEXT_OFFSET, false);
    menuLayout_putButton(&row, DELETE_X, DELETE_WIDTH, text, sCursor == ROW_DELETE, true);
    menuUi_endRow(&row);
}
