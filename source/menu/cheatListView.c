#include "cheatListView.h"
#include "activeCheats.h"
#include "cheatData.h"
#include "descriptionView.h"
#include "menuFrame.h"
#include "menuKeys.h"
#include "menuLayout.h"
#include "myCheats.h"
#include "myCheatView.h"
#include "optionsView.h"

// ---- Layout ----

// The mark that shows whether a cheat is on, or the icon of a folder, and the name next to it.
#define STATE_X                 CONTENT_LEFT
#define NAME_X                  31
// The selected row moves this many pixels to the right.
#define FOCUS_SHIFT             4
// The room of the name in the selected row. One of the sprites of the row is the mark.
#define SELECTED_NAME_WIDTH     (CONTENT_RIGHT - NAME_X - FOCUS_SHIFT)
#define NAME_SPRITES            (ROW_SPRITES - 1)
// A folder has an icon next to its name in the header.
#define FOLDER_NAME_X           (HEADER_LEFT + 18)

// The columns of the memory row, from the left. The last one ends at MEMORY_RIGHT.
#define MEMORY_USED_X           MEMORY_LEFT
#define MEMORY_FREE_X           96

// The text that a game without cheats shows instead of the list.
#define EMPTY_LIST_FIRST_Y      84
#define EMPTY_LIST_SECOND_Y     102

// The rows of the list that can be visible: the visible rows and, while the list scrolls, the row on each side.
#define LIST_ROW_CACHE_SIZE     (LIST_VISIBLE_ROWS + 2)

// ---- Timing ----

// Pixels per frame of the animations, so that moving by one row takes as long as one repeat of a key (see menuKeys.c).
#define ANIMATION_SPEED         4
// Names that do not fit scroll in a loop by one pixel per frame, pausing MARQUEE_PAUSE frames at their start.
#define MARQUEE_PAUSE           60

// ---- State ----

typedef enum
{
    ENTRY_CHEAT,
    ENTRY_FOLDER,
    ENTRY_EXTRA_CHEAT,
    ENTRY_MY_CHEAT
} EntryType;

/// @brief A row of the list, as read from the database.
typedef struct
{
    u32 item;
    u8 type;
    u8 enabledInFolder;
    char name[ROW_TEXT_LENGTH + 1];
} row_t;

// Navigation: the open folder, the position in the root list while a folder is open, and the position in the current
// list.
static bool sInFolder;
static u32 sFolderItem;
static u32 sFolderChildCount;
static bool sFolderOneOnly;
static char sFolderName[SELECTED_NAME_LENGTH + 1];
static u32 sFolderNameRight; // the end of the room of the name, next to the longest position in the folder
static u32 sFolderScrollLength;
static u32 sFolderMarqueeTimer;
static u32 sFolderMarqueeOffset;
static u32 sRootCursor;
static u32 sRootTop;
static u32 sCursor;
static u32 sListTop;
/// @brief Whether the main list starts with the folder of the cheats of the user.
static bool sHasMyFolder;

// The rows that can be visible, read from the database when the list scrolls. sRows[0] is the entry before sListTop.
static row_t sRows[LIST_ROW_CACHE_SIZE];
static bool sRowsValid;
static int sRowsFirst;

// The full name of the selected entry, which scrolls when it does not fit.
static char sSelectedName[SELECTED_NAME_LENGTH + 1];
static u32 sSelectedScrollLength; // the length of the loop in pixels, or 0 if the name fits
static u32 sSelectedNameCursor; // sCursor + 1 of the entry in sSelectedName, or 0 if none
static u32 sMarqueeTimer;
static u32 sMarqueeOffset;

// Selection animation: the selected entry slides to the right and the entry that was selected before slides back.
// The list is drawn sScrollOffset pixels away from its place and slides to it.
static u32 sFocusEntry;
static int sFocusShift;
static u32 sUnfocusEntry;
static int sUnfocusShift;
static int sBarY;
static int sScrollOffset;
static int sThumbY;

// ---- Rows ----

u32 cheatListView_getEntryCount(void)
{
    return sInFolder ? sFolderChildCount : sHasMyFolder + gData->rootCount + gData->extraCheatCount;
}

bool cheatListView_hasRows(void)
{
    return sInFolder || cheatListView_getEntryCount() != 0;
}

/// @brief Returns the item of the given entry of the current list, or its index as in cheatData_isEnabled.
static u32 getEntryItem(u32 entry)
{
    if (sInFolder)
        return sFolderItem + 1 + entry;
    if (sHasMyFolder && entry-- == 0)
        return cheatData_getMyFolder();
    if (entry < gData->rootCount)
        return ((const u16*)menuState_getDataPart(gData->rootItemsOffset))[entry];
    return gData->itemCount + entry - gData->rootCount;
}

static void getExtraCheatName(u32 extraIndex, char* dst)
{
    static const char sPrefix[] = "Launcher cheat ";
    memcpy(dst, sPrefix, sizeof(sPrefix) - 1);
    menuText_formatNumber(dst + sizeof(sPrefix) - 1, extraIndex + 1);
}

/// @brief Returns whether the open folder is that of the cheats of the user.
static bool isMyFolderOpen(void)
{
    return sInFolder && sFolderItem == cheatData_getMyFolder();
}

/// @brief Reads the name of the given item (\see getEntryItem) for display, at most maxLength characters.
static void readEntryName(u32 item, char* dst, u32 maxLength)
{
    static const char sMyFolderName[] = "My cheats";
    u32 myFolder = cheatData_getMyFolder();
    if (item < gData->itemCount)
        cheatData_readItemName(item, dst, maxLength);
    else if (item < myFolder)
        getExtraCheatName(item - gData->itemCount, dst);
    else if (item == myFolder)
        memcpy(dst, sMyFolderName, sizeof(sMyFolderName));
    else
        memcpy(dst, myCheats_get(item - myFolder - 1)->name, MY_CHEAT_NAME_LENGTH + 1);
}

static u32 countEnabledInFolder(u32 folderItem, u32 childCount)
{
    u32 count = 0;
    for (u32 i = 0; i < childCount; i++)
        count += cheatData_isEnabled(folderItem + 1 + i);
    return count;
}

static void loadRow(row_t* row, u32 entry)
{
    row->item = getEntryItem(entry);
    row->enabledInFolder = 0;
    readEntryName(row->item, row->name, ROW_TEXT_LENGTH);
    if (row->item >= gData->itemCount)
    {
        u32 myFolder = cheatData_getMyFolder();
        row->type = row->item < myFolder ? ENTRY_EXTRA_CHEAT : (row->item == myFolder ? ENTRY_FOLDER : ENTRY_MY_CHEAT);
        if (row->item == myFolder)
            row->enabledInFolder = myCheats_getEnabledCount() != 0;
        return;
    }
    u32 flags = cheatData_getItemFlags(row->item);
    row->type = (flags & ITEM_FLAG_FOLDER) ? ENTRY_FOLDER : ENTRY_CHEAT;
    if (row->type == ENTRY_FOLDER)
        row->enabledInFolder = countEnabledInFolder(row->item, cheatData_getFolderSize(row->item, flags)) != 0;
}

/// @brief Makes sRows hold the rows that can be visible. When the list scrolls, the rows that stay are moved instead of
///        being read again.
static void updateRows(void)
{
    int first = (int)sListTop - 1;
    if (sRowsValid && sRowsFirst == first)
        return;
    int move = sRowsValid ? first - sRowsFirst : LIST_ROW_CACHE_SIZE;
    int entryCount = cheatListView_getEntryCount();
    for (int n = 0; n < LIST_ROW_CACHE_SIZE; n++)
    {
        // Go through the rows in the direction in which they move, so that no row is overwritten before it is moved.
        int i = move >= 0 ? n : LIST_ROW_CACHE_SIZE - 1 - n;
        int from = i + move;
        if (from >= 0 && from < LIST_ROW_CACHE_SIZE)
            sRows[i] = sRows[from];
        else if (first + i >= 0 && first + i < entryCount)
            loadRow(&sRows[i], first + i);
    }
    sRowsFirst = first;
    sRowsValid = true;
}

static void resetMarquee(void)
{
    sMarqueeTimer = 0;
    sMarqueeOffset = 0;
}

/// @brief Reads the full name of the selected entry when the selection changed.
static void updateSelectedName(void)
{
    if (sSelectedNameCursor == sCursor + 1)
        return;
    sSelectedNameCursor = sCursor + 1;
    resetMarquee();
    sSelectedName[0] = 0;
    if (cheatListView_getEntryCount() != 0)
        readEntryName(getEntryItem(sCursor), sSelectedName, SELECTED_NAME_LENGTH);
    sSelectedScrollLength = menuUi_getScrollLength(sSelectedName, SELECTED_NAME_WIDTH, NAME_SPRITES);
}

void cheatListView_update(void)
{
    updateRows();
    updateSelectedName();
}

// ---- Animation ----

/// @brief Advances the scrolling of a name that is back at its start after length pixels, where it pauses.
static void stepMarquee(u32* timer, u32* offset, u32 length)
{
    if (length == 0 || (*offset == 0 && ++*timer < MARQUEE_PAUSE))
        return;
    *timer = 0;
    if (++*offset == length)
        *offset = 0;
}

/// @brief Scrolls the names of the list that do not fit: the selected name in its row, and the name of the open folder
///        in the header.
static void updateMarquee(void)
{
    stepMarquee(&sMarqueeTimer, &sMarqueeOffset, sSelectedScrollLength);
    if (sInFolder)
        stepMarquee(&sFolderMarqueeTimer, &sFolderMarqueeOffset, sFolderScrollLength);
}

/// @brief Moves value towards target: by half of the distance while it is long, then at the animation speed, so that
///        holding a direction key moves at a constant speed.
static int approach(int value, int target)
{
    int distance = target - value;
    int length = distance < 0 ? -distance : distance;
    int step = length > 16 ? length >> 1 : ANIMATION_SPEED;
    if (step > length)
        step = length;
    return value + (distance < 0 ? -step : step);
}

static int getCursorBarY(void)
{
    return menuLayout_getRowY(sCursor - sListTop);
}

static int getListThumbY(void)
{
    return menuLayout_getThumbY(LIST_VISIBLE_ROWS, sCursor, cheatListView_getEntryCount() - 1);
}

void cheatListView_resetAnimation(void)
{
    sFocusEntry = sCursor;
    sFocusShift = 0;
    sUnfocusShift = 0;
    sBarY = getCursorBarY();
    sScrollOffset = 0;
    sThumbY = getListThumbY();
}

static void updateSelectionAnimation(void)
{
    if (sCursor != sFocusEntry)
    {
        // When the selection returns to the entry that is still sliding back, it continues from where it is.
        int shift = sCursor == sUnfocusEntry ? sUnfocusShift : 0;
        sUnfocusEntry = sFocusEntry;
        sUnfocusShift = sFocusShift;
        sFocusEntry = sCursor;
        sFocusShift = shift;
    }
    sFocusShift = approach(sFocusShift, FOCUS_SHIFT);
    sUnfocusShift = approach(sUnfocusShift, 0);
    sBarY = approach(sBarY, getCursorBarY());
    sScrollOffset = approach(sScrollOffset, 0);
    sThumbY = approach(sThumbY, getListThumbY());
}

void cheatListView_animate(void)
{
    // On another screen, the names stay where they are.
    if (gScreen == SCREEN_LIST)
        updateMarquee();
    updateSelectionAnimation();
}

/// @brief Returns the horizontal shift in pixels of the row of the given entry.
static u32 getEntryShift(u32 entry)
{
    if (entry == sFocusEntry)
        return sFocusShift;
    if (entry == sUnfocusEntry)
        return sUnfocusShift;
    return 0;
}

// ---- Navigation ----

void cheatListView_getRootPosition(u32* cursor, u32* top)
{
    *cursor = sInFolder ? sRootCursor : sCursor;
    *top = sInFolder ? sRootTop : sListTop;
}

u32 cheatListView_getSelectedItem(void)
{
    return getEntryItem(sCursor);
}

const char* cheatListView_getSelectedName(void)
{
    return sSelectedName;
}

/// @brief Selects the given entry, limited to the list, and scrolls the list to show it.
static void setCursor(int cursor)
{
    u32 entryCount = cheatListView_getEntryCount();
    if (cursor >= (int)entryCount)
        cursor = entryCount - 1;
    if (cursor < 0)
        cursor = 0;
    sCursor = cursor;
    u32 previousTop = sListTop;
    if (sCursor < sListTop)
        sListTop = sCursor;
    else if (sCursor >= sListTop + LIST_VISIBLE_ROWS)
        sListTop = sCursor - LIST_VISIBLE_ROWS + 1;
    // The rows stay where they were and slide to their new place, by one row at most.
    sScrollOffset += ((int)sListTop - (int)previousTop) * ROW_HEIGHT;
    if (sScrollOffset > ROW_HEIGHT)
        sScrollOffset = ROW_HEIGHT;
    else if (sScrollOffset < -ROW_HEIGHT)
        sScrollOffset = -ROW_HEIGHT;
}

void cheatListView_start(void)
{
    sHasMyFolder = myCheats_getCount() != 0;
    sCursor = gData->rootCursor;
    sListTop = gData->rootTop;
    setCursor(sCursor);
    cheatListView_resetAnimation();
}

/// @brief Moves the cursor by the given number of entries. Single steps wrap around at the ends of the list.
static void moveCursor(int move)
{
    int cursor = (int)sCursor + move;
    int entryCount = cheatListView_getEntryCount();
    if (move == -1 && cursor < 0)
        cursor = entryCount - 1;
    else if (move == 1 && cursor >= entryCount)
        cursor = 0;
    setCursor(cursor);
}

static void openFolder(u32 folderItem)
{
    bool isMyFolder = folderItem == cheatData_getMyFolder();
    u32 flags = isMyFolder ? 0 : cheatData_getItemFlags(folderItem);
    sRootCursor = sCursor;
    sRootTop = sListTop;
    sInFolder = true;
    sFolderItem = folderItem;
    sFolderChildCount = isMyFolder ? myCheats_getCount() : cheatData_getFolderSize(folderItem, flags);
    sFolderOneOnly = (flags >> 24) == ITEM_ONE_ONLY_FOLDER;
    readEntryName(folderItem, sFolderName, SELECTED_NAME_LENGTH);
    sFolderMarqueeTimer = 0;
    sFolderMarqueeOffset = 0;
    // The room of the name does not change with the position.
    u32 length;
    sFolderNameRight = HEADER_TEXT_RIGHT - menuLayout_getPositionWidth(sFolderChildCount, &length) - HEADER_GAP;
    sFolderScrollLength = menuUi_getScrollLength(sFolderName, sFolderNameRight - FOLDER_NAME_X,
        HEADER_TEXT_SPRITES - CLOCK_SPRITES - 1 - length);
    sCursor = 0;
    sListTop = 0;
    sRowsValid = false;
    sSelectedNameCursor = 0;
    cheatListView_resetAnimation();
}

static void closeFolder(void)
{
    sInFolder = false;
    sCursor = sRootCursor;
    sListTop = sRootTop;
    sRowsValid = false;
    sSelectedNameCursor = 0;
    cheatListView_resetAnimation();
}

void cheatListView_updateMyCheats(void)
{
    bool hasMyFolder = myCheats_getCount() != 0;
    if (isMyFolderOpen())
    {
        sFolderChildCount = myCheats_getCount();
        if (hasMyFolder)
        {
            // The last page stays full.
            if (sListTop != 0 && sListTop + LIST_VISIBLE_ROWS > sFolderChildCount)
                sListTop--;
            setCursor(sCursor);
        }
        else
        {
            closeFolder();
        }
    }
    if (hasMyFolder != sHasMyFolder)
    {
        // The folder comes first, so the same entry stays selected if the other ones move.
        u32* cursor = sInFolder ? &sRootCursor : &sCursor;
        u32* top = sInFolder ? &sRootTop : &sListTop;
        sHasMyFolder = hasMyFolder;
        if (hasMyFolder && gData->rootCount + gData->extraCheatCount != 0)
        {
            ++*cursor;
            // The folder is visible if the list was at its start.
            if (*top != 0 || *cursor == LIST_VISIBLE_ROWS)
                ++*top;
        }
        else if (!hasMyFolder)
        {
            if (*cursor != 0)
                --*cursor;
            if (*top != 0)
                --*top;
        }
    }
    sRowsValid = false;
    sSelectedNameCursor = 0;
    cheatListView_resetAnimation();
}

/// @brief Opens the selected folder, or turns the selected cheat on or off. In a folder where at most one cheat can be
///        on, turning a cheat on turns the others off.
static void toggleEntry(void)
{
    if (cheatListView_getEntryCount() == 0)
        return;
    u32 item = getEntryItem(sCursor);
    u32 myFolder = cheatData_getMyFolder();
    if (item == myFolder || (item < gData->itemCount && (cheatData_getItemFlags(item) & ITEM_FLAG_FOLDER)))
    {
        openFolder(item);
        return;
    }
    if (item > myFolder && !myCheats_isForCurrentMode(item - myFolder - 1))
    {
        menuFrame_showMessage(gResident->dsiMode ? "This cheat needs DS mode" : "This cheat needs DSi mode");
        return;
    }
    bool enable = !cheatData_isEnabled(item);
    if (enable && sInFolder && sFolderOneOnly)
    {
        for (u32 i = 0; i < sFolderChildCount; i++)
            cheatData_setEnabled(sFolderItem + 1 + i, false);
    }
    cheatData_setEnabled(item, enable);
    gCheatsChanged = true;
}

/// @brief Turns off all cheats of the open folder, or all cheats when no folder is open.
static void disableAll(void)
{
    if (sInFolder)
    {
        for (u32 i = 0; i < sFolderChildCount; i++)
            cheatData_setEnabled(sFolderItem + 1 + i, false);
    }
    else
    {
        cheatData_disableAll();
    }
    // The folder rows show whether a cheat in them is on, so they are read again.
    sRowsValid = false;
    gCheatsChanged = true;
    menuFrame_showMessage(sInFolder ? "All cheats in this folder off" : "All cheats off");
}

/// @brief Opens the description of the selected entry, or the screen that changes a cheat of the user.
static void openInfo(void)
{
    if (cheatListView_getEntryCount() == 0)
        return;
    u32 item = getEntryItem(sCursor);
    u32 myFolder = cheatData_getMyFolder();
    if (item > myFolder)
        myCheatView_open(item - myFolder - 1);
    else if (item != myFolder)
        descriptionView_open();
}

bool cheatListView_handleKeys(u32 keys, u32 pressed)
{
    if (pressed & KEY_R)
    {
        optionsView_open();
        return true;
    }
    if (pressed & KEY_SELECT)
    {
        openInfo();
        return true;
    }
    if (pressed & KEY_X)
    {
        if (cheatListView_getEntryCount() != 0)
            disableAll();
        return true;
    }
    if (pressed & KEY_B)
    {
        if (!sInFolder)
            return false;
        closeFolder();
        return true;
    }

    u32 directions = menuKeys_repeatDirections(keys, pressed);
    if (directions & KEY_LEFT)
        moveCursor(-LIST_VISIBLE_ROWS);
    else if (directions & KEY_RIGHT)
        moveCursor(LIST_VISIBLE_ROWS);
    else if (directions & KEY_UP)
        moveCursor(-1);
    else if (directions & KEY_DOWN)
        moveCursor(1);

    if (pressed & KEY_A)
        toggleEntry();
    return true;
}

// ---- Drawing ----

void cheatListView_drawSelection(void)
{
    menuUi_setBar(cheatListView_getEntryCount() != 0, sBarY);
    menuUi_setThumb(cheatListView_getEntryCount() > LIST_VISIBLE_ROWS, sThumbY);
}

void cheatListView_drawHeader(text_row_t* row)
{
    u32 entryCount = cheatListView_getEntryCount();
    if (entryCount != 0)
        menuLayout_putPosition(row, sCursor + 1, entryCount);
    if (sInFolder)
    {
        menuUi_putText(row, HEADER_LEFT, SYMBOL_FOLDER, HEADER_TEXT_RIGHT, COLOR_HEADER_TEXT);
        menuUi_putScrollingText(row, FOLDER_NAME_X, sFolderNameRight, sFolderName, sFolderMarqueeOffset,
            COLOR_HEADER_WHITE);
        return;
    }
    menuUi_putTitle(row, TITLE_CHEAT_MENU);
}

void cheatListView_putKeys(text_row_t* row)
{
    bool hasEntries = cheatListView_getEntryCount() != 0;
    u32 x = FOOTER_LEFT;
    if (hasEntries)
    {
        const row_t* selected = &sRows[sCursor - sRowsFirst];
        // For a cheat, the text is the state that A changes it to.
        const char* keys = selected->type == ENTRY_FOLDER ? KEY_ICON_A "Open" :
            (cheatData_isEnabled(selected->item) ? KEY_ICON_A "Off" : KEY_ICON_A "On");
        x = menuLayout_putKey(row, x, keys, KEY_ICON_A "Open");
    }
    x = menuLayout_putKey(row, x, sInFolder ? KEY_ICON_B "Back" : KEY_ICON_B "Exit", KEY_ICON_B "Back");
    if (hasEntries)
    {
        // The folder of the cheats of the user has no information.
        static const char sInfo[] = KEY_ICON_SELECT "Info";
        x = menuLayout_putKey(row, x, getEntryItem(sCursor) == cheatData_getMyFolder() ? "" : sInfo, sInfo);
    }
    menuUi_putKeys(row, x, KEY_ICON_R "More", COLOR_TEXT);
}

/// @brief Draws the given entry of the list, which must be in sRows, in the row at line y.
static void drawEntry(u32 entry, int y)
{
    const row_t* entryRow = &sRows[entry - sRowsFirst];
    bool selected = entry == sCursor;
    u32 shift = getEntryShift(entry);
    // While the bar moves, it is behind the row that it covers for the most part.
    int distance = y - sBarY;
    text_row_t row;
    menuUi_beginRow(&row, y + ROW_TEXT_OFFSET, distance > -ROW_HEIGHT / 2 && distance <= ROW_HEIGHT / 2);
    u32 color;
    if (entryRow->type == ENTRY_FOLDER)
    {
        menuUi_putText(&row, STATE_X + shift, SYMBOL_FOLDER, CONTENT_RIGHT,
            entryRow->enabledInFolder ? COLOR_GREEN : COLOR_CYAN);
        color = COLOR_CYAN;
    }
    else if (cheatData_isEnabled(entryRow->item))
    {
        menuUi_putCheckMark(&row, STATE_X + shift);
        color = COLOR_WHITE;
    }
    else
    {
        menuUi_putText(&row, STATE_X + shift, SYMBOL_RING, CONTENT_RIGHT, COLOR_DIM);
        color = COLOR_TEXT;
    }
    if (selected)
        menuUi_putScrollingText(&row, NAME_X + shift, CONTENT_RIGHT, sSelectedName, sMarqueeOffset, color);
    else
        menuUi_putText(&row, NAME_X + shift, entryRow->name, CONTENT_RIGHT, color);
    menuUi_endRow(&row);
}

static void drawList(void)
{
    int entryCount = cheatListView_getEntryCount();
    for (int i = -1; i <= LIST_VISIBLE_ROWS; i++)
    {
        int y = menuLayout_getRowY(0) + i * ROW_HEIGHT + sScrollOffset;
        int entry = (int)sListTop + i;
        // Skip the rows that are completely behind the header or the memory row.
        if (y + ROW_HEIGHT <= CARD_Y + 1 || y >= MEMORY_ROW_Y || entry < 0 || entry >= entryCount)
            continue;
        drawEntry(entry, y);
    }
}

/// @brief Writes the name and the value of a size in bytes from x on, or up to right if x is 0.
static void putSize(text_row_t* row, u32 x, u32 right, const char* name, u32 size, u32 color)
{
    char text[MAX_DIGITS + 3];
    u32 length = menuText_formatNumber(text, size);
    memcpy(&text[length], " B", 3);
    if (x == 0)
        x = right - menuUi_getTextWidth(name) - menuUi_getTextWidth(text);
    x = menuUi_putText(row, x, name, right, COLOR_DIM);
    menuUi_putText(row, x, text, right, color);
}

/// @brief Draws the memory row: how much of the room in the cheat list the enabled cheats and the cheats of the locked
///        values take, how much is free, and the whole room. The row is yellow if the enabled cheats do not fit: some
///        are then skipped when the menu is closed (see activeCheats_update).
static void drawMemoryRow(void)
{
    u32 used = activeCheats_getUsedSize();
    u32 max = activeCheats_getCapacity();
    bool fits = used <= max;
    u32 color = fits ? COLOR_WHITE : COLOR_YELLOW;
    text_row_t row;
    menuUi_beginMemoryRow(&row, used, max, fits ? COLOR_GREEN : COLOR_YELLOW);
    putSize(&row, MEMORY_USED_X, MEMORY_RIGHT, "Used ", used, color);
    putSize(&row, MEMORY_FREE_X, MEMORY_RIGHT, "Free ", fits ? max - used : 0, color);
    putSize(&row, 0, MEMORY_RIGHT, "Max ", max, COLOR_WHITE);
    menuUi_endRow(&row);
}

/// @brief Draws the text of a game without cheats, or whose cheats cannot be read. The parasite only installs the menu
///        for it if the cheat search is available.
static void drawEmptyList(void)
{
    static const char sHint[] = "Press " KEY_ICON_R "to use the cheat search";
    const char* text = gData->databaseStatus == CHEAT_DATABASE_OK ? "No cheats for this game" :
        "Can't read usrcheat.dat";
    menuLayout_drawCenteredRow(text, EMPTY_LIST_FIRST_Y, COLOR_WHITE);
    text_row_t row;
    menuUi_beginRow(&row, EMPTY_LIST_SECOND_Y, false);
    menuUi_putKeys(&row, (SCREEN_WIDTH - menuUi_getKeysWidth(sHint)) >> 1, sHint, COLOR_TEXT);
    menuUi_endRow(&row);
}

void cheatListView_draw(void)
{
    if (!cheatListView_hasRows())
    {
        drawEmptyList();
        return;
    }
    drawList();
    drawMemoryRow();
}
