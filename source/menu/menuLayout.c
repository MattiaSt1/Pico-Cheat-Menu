#include "menuLayout.h"

u32 menuLayout_getRowY(u32 row)
{
    return FIRST_ROW_Y + row * ROW_HEIGHT;
}

int menuLayout_getThumbY(u32 rows, u32 position, u32 last)
{
    u32 range = rows * ROW_HEIGHT - THUMB_HEIGHT;
    return FIRST_ROW_Y + (last != 0 ? divide(range * position, last) : 0);
}

u32 menuLayout_getPositionWidth(u32 count, u32* length)
{
    char position[POSITION_LENGTH + 1];
    u32 characters = menuText_formatPosition(position, count, count);
    if (length)
        *length = characters;
    return (characters - 1) * DIGIT_WIDTH + menuUi_getAdvance('/');
}

void menuLayout_putPosition(text_row_t* row, u32 number, u32 count)
{
    char position[POSITION_LENGTH + 1];
    menuText_formatPosition(position, number, count);
    menuUi_putTextRight(row, HEADER_TEXT_RIGHT, position, COLOR_HEADER_TEXT);
}

void menuLayout_drawCenteredRow(const char* text, int textY, u32 color)
{
    text_row_t row;
    menuUi_beginRow(&row, textY, false);
    menuUi_putTextCentered(&row, text, color);
    menuUi_endRow(&row);
}

void menuLayout_drawLine(int y)
{
    text_row_t row;
    menuUi_beginRow(&row, y, false);
    menuUi_putLine(&row);
    menuUi_endRow(&row);
}

u32 menuLayout_putKey(text_row_t* row, u32 x, const char* keys, const char* widest)
{
    menuUi_putKeys(row, x, keys, COLOR_TEXT);
    return x + menuUi_getKeysWidth(widest) + FOOTER_KEY_GAP;
}

u32 menuLayout_putMainKeys(text_row_t* row, const char* keys)
{
    u32 x = menuLayout_putKey(row, FOOTER_LEFT, keys, KEY_ICON_A "Change");
    return menuLayout_putKey(row, x, KEY_ICON_B "Back", KEY_ICON_B "Back");
}

void menuLayout_putDigitKeys(text_row_t* row, u32 x)
{
    menuUi_putKeys(row, x, KEY_ICON_LEFT_RIGHT KEY_ICON_UP_DOWN "Digit", COLOR_TEXT);
}

void menuLayout_putBoxText(text_row_t* row, u32 x, u32 width, const char* text, u32 color)
{
    menuUi_putText(row, x + ((width - menuUi_getTextWidth(text)) >> 1), text, x + width, color);
}

void menuLayout_putButton(text_row_t* row, u32 x, u32 width, const char* text, bool selected, bool enabled)
{
    u32 color = !enabled ? COLOR_DISABLED : (selected ? COLOR_WHITE : COLOR_HEADER_WHITE);
    // The selected box is not part of the row.
    row->onBar = selected;
    menuLayout_putBoxText(row, x, width, text, color);
    row->onBar = false;
    if (!selected)
        menuUi_putBox(row, x, width, enabled);
}
