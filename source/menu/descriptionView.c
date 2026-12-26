#include "descriptionView.h"
#include "cheatData.h"
#include "cheatListView.h"
#include "menuKeys.h"
#include "menuLayout.h"

// The name of the entry, a line and the rows of the note, which are closer together than the rows of the list so that
// more of the note fits. All rows are centered. A long name takes more rows, and leaves as many fewer rows for the
// note.
#define DESCRIPTION_FIRST_Y     (FIRST_ROW_Y + 3)
#define DESCRIPTION_ROW_HEIGHT  12
#define DESCRIPTION_LINE_GAP    13 // from the last row of the name to the line
#define DESCRIPTION_NOTE_GAP    6  // from the line to the first row of the note
#define DESCRIPTION_WIDTH       216
#define DESCRIPTION_NAME_ROWS   3
#define DESCRIPTION_ROWS        10
// A longer note is cut.
#define DESCRIPTION_MAX_ROWS    128

// The note in the game's block, the rows of the name, where each row of the note starts, and the rows of the note that
// are visible.
static u32 sNoteStart;
static u32 sNoteEnd;
static char sNameRows[DESCRIPTION_NAME_ROWS][ROW_TEXT_LENGTH + 1];
static u32 sNameRowCount;
static u16 sRowOffsets[DESCRIPTION_MAX_ROWS]; // from sNoteStart
static u32 sRowCount;
static bool sNoteCut; // the note has more rows
static u32 sTop;
static char sRows[DESCRIPTION_ROWS][ROW_TEXT_LENGTH + 2]; // with room for an ellipsis

/// @brief Returns the next character of the note at *offset as it is drawn: '\n' for a line break (LF, CR or CR LF), a
///        space for other control characters, and 0 at the end of the note.
static char readNoteChar(u32* offset)
{
    u32 c = cheatData_readUtf8(offset, sNoteEnd);
    if (c == '\r')
    {
        u32 next = *offset;
        if (cheatData_readUtf8(&next, sNoteEnd) == '\n')
            *offset = next;
        return '\n';
    }
    if (c == '\n' || c == 0)
        return (char)c;
    if (c < 0x20 || c == 0x7F)
        return ' ';
    return cheatData_toDisplayChar(c);
}

/// @brief Reads the row of the note that starts at offset into row and returns the offset of the next row. Words that
///        do not fit wrap to the next row; a word longer than a row is split.
static u32 readNoteRow(u32 offset, char* row)
{
    u32 length = 0;
    u32 width = 0;
    u32 sprites = 0;
    u32 spaceLength = 0;
    u32 afterSpace = 0;
    while (offset < sNoteEnd)
    {
        u32 next = offset;
        char c = readNoteChar(&next);
        if (c == 0 || c == '\n')
        {
            offset = next;
            break;
        }
        width += menuUi_getAdvance(c);
        sprites += c != ' ';
        if (width > DESCRIPTION_WIDTH || sprites > ROW_SPRITES || length == ROW_TEXT_LENGTH)
        {
            if (c == ' ')
            {
                // Spaces at a wrap do not start the next row, and neither does a line break right after them.
                do
                {
                    offset = next;
                    c = readNoteChar(&next);
                } while (c == ' ');
                if (c == '\n')
                    offset = next;
            }
            else if (afterSpace != 0 && spaceLength != 0)
            {
                // The last word does not fit: it starts the next row.
                length = spaceLength;
                offset = afterSpace;
            }
            break;
        }
        if (c == ' ')
        {
            spaceLength = length;
            afterSpace = next;
        }
        row[length++] = c;
        offset = next;
    }
    while (length != 0 && row[length - 1] == ' ')
        length--;
    row[length] = 0;
    return offset;
}

/// @brief Returns whether the note has visible characters from offset on.
static bool hasNoteText(u32 offset)
{
    char c;
    while ((c = readNoteChar(&offset)) != 0)
    {
        if (c != ' ' && c != '\n')
            return true;
    }
    return false;
}

/// @brief Splits the selected name into the rows of the description view. Names wrap between words, and a word longer
///        than a row is split. The last row holds more than it can show if the name does not fit, so it is drawn with
///        an ellipsis.
static void splitName(void)
{
    memset(sNameRows, 0, sizeof(sNameRows));
    const char* name = cheatListView_getSelectedName();
    u32 row = 0;
    while (*name != 0 && row < DESCRIPTION_NAME_ROWS)
    {
        u32 length = menuUi_getFittingLength(name, DESCRIPTION_WIDTH, ROW_SPRITES);
        if (name[length] != 0 && row == DESCRIPTION_NAME_ROWS - 1)
        {
            length = stringLength(name);
        }
        else if (name[length] != 0)
        {
            u32 end = length;
            while (end != 0 && name[end] != ' ')
                end--;
            if (end != 0)
                length = end;
        }
        if (length > ROW_TEXT_LENGTH)
            length = ROW_TEXT_LENGTH;
        memcpy(sNameRows[row++], name, length);
        name += length;
        while (*name == ' ')
            name++;
    }
    sNameRowCount = row != 0 ? row : 1;
}

/// @brief Returns how many rows of the note are visible.
static u32 getVisibleRows(void)
{
    return DESCRIPTION_ROWS + 1 - sNameRowCount;
}

u32 descriptionView_getTop(void)
{
    return sTop;
}

u32 descriptionView_getLastTop(void)
{
    u32 visible = getVisibleRows();
    return sRowCount > visible ? sRowCount - visible : 0;
}

/// @brief Finds the rows of the note between sNoteStart and sNoteEnd, without empty rows at the end.
static void findRows(void)
{
    char row[ROW_TEXT_LENGTH + 1];
    u32 offset = sNoteStart;
    u32 count = 0;
    sRowCount = 0;
    while (count < DESCRIPTION_MAX_ROWS && offset < sNoteEnd && !cheatData_hasError())
    {
        if (offset - sNoteStart > 0xFFFF)
            break;
        sRowOffsets[count++] = offset - sNoteStart;
        offset = readNoteRow(offset, row);
        if (row[0] != 0)
            sRowCount = count;
    }
    sNoteCut = !cheatData_hasError() && hasNoteText(offset);
}

/// @brief Reads the visible rows of the note, from sTop on.
static void loadRows(void)
{
    memset(sRows, 0, sizeof(sRows));
    u32 visible = getVisibleRows();
    for (u32 i = 0; i < visible && sTop + i < sRowCount && !cheatData_hasError(); i++)
        readNoteRow(sNoteStart + sRowOffsets[sTop + i], sRows[i]);

    if (sNoteCut && sTop == descriptionView_getLastTop())
    {
        char* last = sRows[visible - 1];
        memcpy(&last[stringLength(last)], SYMBOL_ELLIPSIS, 2);
    }

    const char* message = NULL;
    if (cheatData_takeError())
    {
        // The error is shown here instead of in the footer, which has the keys.
        message = "Error reading description.";
        memset(sRows, 0, sizeof(sRows));
        sRowCount = 0;
        sTop = 0;
    }
    else if (sRowCount == 0)
    {
        message = "No description available.";
    }
    if (message)
        memcpy(sRows[0], message, stringLength(message));
}

void descriptionView_scroll(int top)
{
    int last = descriptionView_getLastTop();
    if (top > last)
        top = last;
    if (top < 0)
        top = 0;
    if (top == (int)sTop)
        return;
    sTop = top;
    loadRows();
}

void descriptionView_open(void)
{
    if (cheatListView_getEntryCount() == 0)
        return;
    gScreen = SCREEN_DESCRIPTION;
    sNoteStart = 0;
    sNoteEnd = 0;
    splitName();
    // An item starts with its flags, its name and its note. Extra cheats have no note.
    u32 item = cheatListView_getSelectedItem();
    if (item < gData->itemCount)
    {
        u32 offset = cheatData_getItemOffset(item);
        u32 end = cheatData_getItemEnd(item);
        if (offset >= end || end > gData->blockSize)
        {
            cheatData_setError();
        }
        else
        {
            offset += 4;
            if (cheatData_skipString(&offset, end))
            {
                sNoteStart = offset;
                if (cheatData_skipString(&offset, end))
                    sNoteEnd = offset - 1;
            }
        }
    }
    sTop = 0;
    findRows();
    loadRows();
}

void descriptionView_drawSelection(void)
{
    u32 last = descriptionView_getLastTop();
    menuUi_setBar(false, 0);
    menuUi_setThumb(last != 0, menuLayout_getThumbY(CARD_ROWS, sTop, last));
}

void descriptionView_draw(void)
{
    int y = DESCRIPTION_FIRST_Y;
    for (u32 i = 0; i < sNameRowCount; i++)
        menuLayout_drawCenteredRow(sNameRows[i], y + i * DESCRIPTION_ROW_HEIGHT, COLOR_CYAN);
    y += (sNameRowCount - 1) * DESCRIPTION_ROW_HEIGHT + DESCRIPTION_LINE_GAP;
    menuLayout_drawLine(y);
    y += DESCRIPTION_NOTE_GAP;
    for (u32 i = 0; i < getVisibleRows(); i++)
        menuLayout_drawCenteredRow(sRows[i], y + i * DESCRIPTION_ROW_HEIGHT, COLOR_WHITE);
}

void descriptionView_handleKeys(u32 keys, u32 pressed)
{
    if (pressed & (KEY_B | KEY_SELECT))
    {
        gScreen = SCREEN_LIST;
        return;
    }
    u32 directions = menuKeys_repeatDirections(keys, pressed);
    int page = getVisibleRows();
    if (directions & KEY_UP)
        descriptionView_scroll((int)sTop - 1);
    else if (directions & KEY_DOWN)
        descriptionView_scroll((int)sTop + 1);
    else if (directions & KEY_LEFT)
        descriptionView_scroll((int)sTop - page);
    else if (directions & KEY_RIGHT)
        descriptionView_scroll((int)sTop + page);
}

const char* descriptionView_getKeys(void)
{
    return descriptionView_getLastTop() != 0 ? KEY_ICON_UP_DOWN "Scroll" KEY_ICON_B "Back" : KEY_ICON_B "Back";
}
