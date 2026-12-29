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
