// In-game cheat menu.
//
// The menu is a position-independent blob that the parasite stores in the cheat menu file, followed by the cheat menu
// data of the game (see CheatMenuDefinitions.h). When the button combination is pressed, the resident part loads the
// menu image into memory that holds the game's code and calls cheatmenu_entry (entry.s). The menu runs inside the
// interrupt handler of the game, so the game is paused while the menu is open. The image is loaded from the file each
// time, so all static variables start at zero.
//
// The menu lists all cheats of the game from usrcheat.dat, with their folders, followed by the launcher cheats that
// are not in the database. The database stays on the sd card: the menu reads the game's block through its sector runs
// with the DLDI driver of the resident part, which holds the SDK card lock while the menu is open. Only the rows that
// can be visible are kept in memory.
//
// When the menu is closed after changes, the enabled cheats are written to the cheat list, which the arm7 cheat engine
// of Pico Loader runs every vblank, and the enable bits and the position in the list are written back to the cheat
// menu file for the next time. The row below the list shows how much of the room in the cheat list they take.
//
// menuUi.h draws the menu, row by row while the screen is displayed, and restores the game's graphics when the menu is
// closed.
//
// R opens the cheat search (see cheatSearch.h): a screen with the settings of the next search, and a screen with the
// results once few are left, where a value can be written or locked. The state of the search is stored in the cheat
// search file, so it is kept between the times the menu is opened. The cheats of the locked values come first in the
// cheat list.
//
// The menu can also be controlled with the touch screen (see handleTouch): a button at the bottom does the same as the
// button of the console, a tap on a row selects it and presses A, and the pen scrolls the lists.

#include <stddef.h>
#include <nds/ndstypes.h>
#include "../include/picoLoader7.h"
#include "cheatMenuFile.h"
#include "cheatSearch.h"
#include "menuTouch.h"
#include "menuUi.h"

// ---- Keys ----

#define REG_KEYINPUT            (*(vu16*)0x04000130)

// ---- Layout ----

// The memory row is below the list.
#define LIST_VISIBLE_ROWS       (CARD_ROWS - 1)
// The mark that shows whether a cheat is on, or the icon of a folder, and the name next to it.
#define STATE_X                 CONTENT_LEFT
#define NAME_X                  31
// The selected row moves this many pixels to the right.
#define FOCUS_SHIFT             4
// The room of the name in the selected row. One of the sprites of the row is the mark.
#define SELECTED_NAME_WIDTH     (CONTENT_RIGHT - NAME_X - FOCUS_SHIFT)
#define NAME_SPRITES            (ROW_SPRITES - 1)
// More characters than a row can show, since it has ROW_SPRITES characters and spaces.
#define ROW_TEXT_LENGTH         44
#define SELECTED_NAME_LENGTH    96
// A folder has an icon next to its name in the header, and at least this many pixels between its name and the position.
#define FOLDER_NAME_X           (HEADER_LEFT + 18)
#define HEADER_GAP              8

// The columns of the memory row, from the left. The last one ends at MEMORY_RIGHT.
#define MEMORY_USED_X           MEMORY_LEFT
#define MEMORY_FREE_X           96

// The text that a game without cheats shows instead of the list.
#define EMPTY_LIST_FIRST_Y      84
#define EMPTY_LIST_SECOND_Y     102

// The rows of the list that can be visible: the visible rows and, while the list scrolls, the row on each side.
#define LIST_ROW_CACHE_SIZE     (LIST_VISIBLE_ROWS + 2)

// The description view: the name of the entry, a line and the rows of the note, which are closer together than the rows
// of the list so that more of the note fits. All rows are centered. A long name takes more rows, and leaves as many
// fewer rows for the note.
#define DESCRIPTION_FIRST_Y     (FIRST_ROW_Y + 3)
#define DESCRIPTION_ROW_HEIGHT  12
#define DESCRIPTION_LINE_GAP    13 // from the last row of the name to the line
#define DESCRIPTION_NOTE_GAP    6  // from the line to the first row of the note
#define DESCRIPTION_WIDTH       216
#define DESCRIPTION_NAME_ROWS   3
#define DESCRIPTION_ROWS        10
// A longer note is cut.
#define DESCRIPTION_MAX_ROWS    128

// ---- Timing ----

// Holding a direction key repeats it after REPEAT_DELAY frames, then every REPEAT_RATE frames.
#define REPEAT_DELAY            20
#define REPEAT_RATE             4
// Pixels per frame of the animations, so that moving by one row takes as long as one key repeat.
#define ANIMATION_SPEED         ((ROW_HEIGHT + REPEAT_RATE - 1) / REPEAT_RATE)
// Number of vblank lines that drawFrame needs at least before the first line is displayed.
#define VBLANK_DRAW_LINES       12
// Names that do not fit scroll in a loop by one pixel per frame, pausing MARQUEE_PAUSE frames at their start.
#define MARQUEE_PAUSE           60
#define MESSAGE_FRAMES          120

// ---- Touch screen ----

// The scrollbar can be touched from here to the right edge of the screen.
#define SCROLLBAR_TOUCH_X       (CONTENT_RIGHT + 1)
// A pen that moves this many pixels up or down scrolls the list instead of selecting a row.
#define TOUCH_SCROLL_DISTANCE   6
// Holding the pen on an entry of the list for this many frames opens its description.
#define TOUCH_HOLD_FRAMES       40
// The digits of a number can be touched up to this many pixels above and below their row.
#define TOUCH_DIGIT_MARGIN      5

// ---- Cheat search ----

// The screen with the settings of the search: the settings, a line, the actions, a line and a few rows that tell what
// to do next. The lines are lower than the other rows.
#define OPTION_X                (CONTENT_LEFT + 2)
#define OPTION_LINE_HEIGHT      7
#define OPTION_CHOICE_LEFT      124 // the arrows next to a value that Left and Right change
#define OPTION_CHOICE_RIGHT     234
#define SEARCH_HINT_ROWS        3
#define SEARCH_HINT_FIRST_Y     132
#define SEARCH_HINT_ROW_HEIGHT  12
// The screen with the results has a row with the names of its columns.
#define RESULT_FIRST_ROW        1
#define RESULT_VISIBLE_ROWS     (CARD_ROWS - RESULT_FIRST_ROW)
// The columns of a row of the results: the address, the end of the value, and the lock with its text.
#define RESULT_ADDRESS_X        OPTION_X
#define RESULT_VALUE_RIGHT      166
#define RESULT_LOCK_X           184
#define RESULT_LOCK_TEXT_X      198
// Digits of the largest number that the menu shows, 4294967295.
#define MAX_DIGITS              10
// Characters of the longest position in a list, such as 12/345.
#define POSITION_LENGTH         (2 * MAX_DIGITS + 1)

// ---- Database ----

#define SECTOR_SIZE             CHEAT_MENU_SECTOR_SIZE
#define SECTOR_CACHE_SIZE       4

#define ITEM_FLAG_FOLDER        (1u << 28)
#define ITEM_SIZE_MASK          0x00FFFFFF
// The top byte of the flags of a folder in which at most one cheat can be on.
#define ITEM_ONE_ONLY_FOLDER    0x11

// Returned by readCheatOpcodes when the opcodes do not fit in the room left in the cheat list.
#define OPCODES_DO_NOT_FIT      0xFFFFFFFF

// ---- Interface ----

// Called by cheatmenu_entry in entry.s.
u32 cheatmenu_main(cheat_menu_resident_t* resident, u32 numberOfCheats);

// ---- State ----

// The screens of the cheat search.
enum
{
    SEARCH_CLOSED,
    SEARCH_OPTIONS,
    SEARCH_RESULTS
};

// The options on the screen with the settings of the search, from the top.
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

// The values of sTouchTarget.
enum
{
    TOUCH_NOTHING,
    TOUCH_BUTTON,
    TOUCH_SCROLLBAR,
    TOUCH_ROW,
    TOUCH_SCROLLING
};

// What handleEditKeys did with the keys.
enum
{
    EDIT_CONTINUE,
    EDIT_CONFIRMED,
    EDIT_CANCELLED
};

typedef enum
{
    ENTRY_CHEAT,
    ENTRY_FOLDER,
    ENTRY_EXTRA_CHEAT
} EntryType;

// A row of the list, as read from the database.
typedef struct
{
    u32 item;
    u8 type;
    u8 enabledInFolder;
    char name[ROW_TEXT_LENGTH + 1];
} row_t;

static cheat_menu_resident_t* sResident;
static cheat_menu_data_t* sData;
// Number of cheats in the cheat list, including the marker.
static u32 sNumberOfCheats;

// Navigation. An entry is a position in the current list: the root list or the cheats of the open folder.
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
static bool sChanged;
static u32 sRepeatTimer;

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

// The description view: the rows of the name, where each row of the note starts, and the rows of the note that are
// visible.
static bool sDescriptionOpen;
static u32 sDescriptionStart;
static u32 sDescriptionEnd;
static char sDescriptionNameRows[DESCRIPTION_NAME_ROWS][ROW_TEXT_LENGTH + 1];
static u32 sDescriptionNameRowCount;
static u16 sDescriptionRowOffsets[DESCRIPTION_MAX_ROWS]; // from sDescriptionStart
static u32 sDescriptionRowCount;
static bool sDescriptionCut; // the note has more rows
static u32 sDescriptionTop;
static char sDescriptionRows[DESCRIPTION_ROWS][ROW_TEXT_LENGTH + 2]; // with room for an ellipsis

// The message on the status row, if any, and the number of frames until it disappears (0 to keep it).
static const char* sMessage;
static u32 sMessageTimer;

// Set when the database cannot be read; the main loop reports it.
static bool sDatabaseError;

// A message that is composed at runtime.
static char sMessageBuffer[MAX_DIGITS + 9];

// The cheat search: the open screen, its state as read from the cheat search file, the selected option and the
// selected result.
static u32 sSearchScreen;
static cheat_search_state_t sSearch __attribute__((aligned(32)));
static bool sSearchLoaded;
static u32 sOptionCursor;
static u32 sResultCursor;
static u32 sResultTop;
static u32 sProgressPercent;

// The number that is edited, the search value or the value of a result, one decimal digit per entry from the most
// significant one.
static bool sEditing;
static u8 sEditDigits[MAX_DIGITS];
static u32 sEditDigitCount;
static u32 sEditPosition;

// What the pen does since it went down: it holds buttons, moves the scrollbar, or is on the rows of the card.
static u32 sTouchTarget;
static u32 sTouchKeys; // the buttons to hold, or to press if the pen goes up on the same row
static int sTouchY;
static int sTouchTop; // the first visible row when the pen went down
static u32 sTouchFrames;

static u8 sSectorCache[SECTOR_CACHE_SIZE][SECTOR_SIZE] __attribute__((aligned(32)));
static u32 sSectorCacheTags[SECTOR_CACHE_SIZE]; // block sector + 1, or 0 if the slot is empty
static u32 sSectorCacheNext;

// ---- Utilities ----

static const u32 sPowersOfTen[MAX_DIGITS] =
{
    1000000000, 100000000, 10000000, 1000000, 100000, 10000, 1000, 100, 10, 1
};

// Formats a decimal number without division. Returns its length.
static u32 formatNumber(char* dst, u32 value)
{
    u32 length = 0;
    for (u32 i = 0; i < MAX_DIGITS; i++)
    {
        u32 digit = 0;
        while (value >= sPowersOfTen[i])
        {
            value -= sPowersOfTen[i];
            digit++;
        }
        if (digit != 0 || length != 0 || i == MAX_DIGITS - 1)
            dst[length++] = '0' + digit;
    }
    dst[length] = 0;
    return length;
}

// Formats "<number>/<count>". Returns its length, which is at most POSITION_LENGTH.
static u32 formatPosition(char* dst, u32 number, u32 count)
{
    u32 length = formatNumber(dst, number);
    dst[length++] = '/';
    return length + formatNumber(&dst[length], count);
}

// Formats a number as 8 hexadecimal digits.
static void formatHex(char* dst, u32 value)
{
    for (u32 i = 0; i < 8; i++)
    {
        u32 digit = (value >> (28 - i * 4)) & 0xF;
        dst[i] = digit < 10 ? '0' + digit : 'A' + digit - 10;
    }
    dst[8] = 0;
}

// Formats "<count> result" or "<count> results". Returns its length.
static u32 formatResultCount(char* dst, u32 count)
{
    u32 length = formatNumber(dst, count);
    const char* unit = count == 1 ? " result" : " results";
    u32 unitLength = stringLength(unit);
    memcpy(&dst[length], unit, unitLength + 1);
    return length + unitLength;
}

// Shows a message on the status row for MESSAGE_FRAMES frames.
static void showMessage(const char* message)
{
    sMessage = message;
    sMessageTimer = MESSAGE_FRAMES;
}

// Returns the pressed keys as set bits.
static inline u32 readKeys(void)
{
    return ~REG_KEYINPUT & KEY_MASK;
}

// Returns the part of the cheat menu data at the given offset.
static inline void* getDataPart(u32 offset)
{
    return (u8*)sData + offset;
}

// ---- Cheat menu file ----

// Writes the persistent part of the cheat menu data (the enable bits and the position in the list) back to the menu
// image in the cheat menu file, for the next time the menu is opened. The data starts at a sector boundary of the
// image.
static bool savePersistentData(void)
{
    u32 bytes = (sData->persistentSize + SECTOR_SIZE - 1) & ~(SECTOR_SIZE - 1);
    cheatmenu_cleanDataCache(sData, bytes);
    return cheatMenuFile_transfer(sResident, cheatmenu_header.dataOffset / SECTOR_SIZE, bytes / SECTOR_SIZE, sData,
        true);
}

// ---- Cheat search file ----

static bool hasCheatSearch(void)
{
    return sData->searchRunCount != 0;
}

bool cheatSearch_transferSectors(u32 sector, u32 count, void* buffer, bool write)
{
    // The same cache maintenance as in getBlockSector, since the driver may use DMA. The buffer is either a buffer of
    // the menu or the memory of the game, whose values are written to the snapshot.
    u32 size = count * SECTOR_SIZE;
    cheatmenu_cleanDataCache(buffer, size);
    bool ok = sectorRuns_transfer((const dldi_header_t*)sResident->dldiDriver, sData->searchRuns,
        sData->searchRunCount, sector, count, buffer, write);
    if (!write)
    {
        cheatmenu_cleanDataCache(buffer, size);
        cheatmenu_invalidateDataCache(buffer, size);
    }
    return ok;
}

// Reads the state of the cheat search the first time it is needed after the menu was opened. Returns false if there
// is no cheat search or its state cannot be read.
static bool loadSearch(void)
{
    if (!sSearchLoaded && hasCheatSearch() && cheatSearch_load(&sSearch))
        sSearchLoaded = true;
    return sSearchLoaded;
}

// Writes the state of the cheat search back to the cheat search file. Returns false and shows an error on failure.
static bool saveSearch(void)
{
    if (cheatSearch_save(&sSearch))
        return true;
    showMessage("Error writing to the sd card");
    return false;
}

// ---- Database ----

// Returns the given sector of the game's block in usrcheat.dat, counted from the first sector of the block, through
// the sector cache. Returns NULL and sets sDatabaseError if the sector cannot be read.
static const u8* getBlockSector(u32 blockSector)
{
    for (u32 i = 0; i < SECTOR_CACHE_SIZE; i++)
    {
        if (sSectorCacheTags[i] == blockSector + 1)
            return sSectorCache[i];
    }

    u32 sector = blockSector;
    for (u32 i = 0; i < sData->sectorRunCount; i++)
    {
        const cheat_menu_sector_run_t* run = &sData->sectorRuns[i];
        if (sector >= run->count)
        {
            sector -= run->count;
            continue;
        }
        u32 slot = sSectorCacheNext;
        sSectorCacheNext = (slot + 1) % SECTOR_CACHE_SIZE;
        sSectorCacheTags[slot] = 0;
        // The driver may copy the data with the cpu or with DMA. Cleaning the cache before the transfer prevents dirty
        // lines from being written back over the data later; cleaning and invalidating it afterwards keeps the data
        // that the cpu wrote and makes the data written by DMA visible.
        const dldi_header_t* driver = (const dldi_header_t*)sResident->dldiDriver;
        cheatmenu_cleanDataCache(sSectorCache[slot], SECTOR_SIZE);
        if (!((dldi_read_func_t)driver->readSectorsFuncAddress)(run->sector + sector, 1, sSectorCache[slot]))
            break;
        cheatmenu_cleanDataCache(sSectorCache[slot], SECTOR_SIZE);
        cheatmenu_invalidateDataCache(sSectorCache[slot], SECTOR_SIZE);
        sSectorCacheTags[slot] = blockSector + 1;
        return sSectorCache[slot];
    }
    sDatabaseError = true;
    return NULL;
}

// Reads the byte at the given offset of the game's block. Returns false and sets sDatabaseError on failure.
static bool readByte(u32 offset, u8* value)
{
    if (offset >= sData->blockSize)
    {
        sDatabaseError = true;
        return false;
    }
    u32 position = offset + sData->blockSectorOffset;
    const u8* sector = getBlockSector(position / SECTOR_SIZE);
    if (!sector)
        return false;
    *value = sector[position % SECTOR_SIZE];
    return true;
}

// Reads the little-endian word at the given offset of the game's block. Returns false on failure.
static bool readWord(u32 offset, u32* value)
{
    u32 result = 0;
    for (u32 i = 0; i < 4; i++)
    {
        u8 byte;
        if (!readByte(offset + i, &byte))
            return false;
        result |= (u32)byte << (i * 8);
    }
    *value = result;
    return true;
}

// Advances *offset past the zero-terminated string at *offset, which must end before end. Returns false and sets
// sDatabaseError if the string cannot be read.
static bool skipString(u32* offset, u32 end)
{
    u8 c;
    do
    {
        if (*offset >= end)
        {
            sDatabaseError = true;
            return false;
        }
        if (!readByte((*offset)++, &c))
            return false;
    } while (c != 0);
    return true;
}

// Decodes the UTF-8 character at *offset, which must be before end, and advances *offset past it. Returns the code
// point; '?' for an invalid sequence, which never includes the byte that ends it, so a terminator is never skipped;
// or 0 at the terminator, at end and on a read error.
static u32 readUtf8(u32* offset, u32 end)
{
    u8 c;
    if (*offset >= end || !readByte(*offset, &c))
        return 0;
    (*offset)++;
    if (c < 0x80)
        return c;
    u32 count = c >= 0xC2 && c <= 0xDF ? 1 : (c >= 0xE0 && c <= 0xEF ? 2 : (c >= 0xF0 && c <= 0xF4 ? 3 : 0));
    if (count == 0)
        return '?';
    u32 codePoint = c & (0x3F >> count);
    for (u32 i = 0; i < count; i++)
    {
        if (*offset >= end || !readByte(*offset, &c) || (c & 0xC0) != 0x80)
            return '?';
        (*offset)++;
        codePoint = (codePoint << 6) | (c & 0x3F);
    }
    // Overlong encodings, surrogates and values beyond Unicode are invalid.
    static const u32 sMinimum[] = { 0x80, 0x800, 0x10000 };
    if (codePoint < sMinimum[count - 1] || codePoint > 0x10FFFF || (codePoint >= 0xD800 && codePoint <= 0xDFFF))
        return '?';
    return codePoint;
}

// ASCII replacements for the Latin-1 characters 0xC0-0xFF, which the font does not have (letters lose their accents).
static const char sLatin1ToAscii[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYPsaaaaaaaceeeeiiiidnooooo/ouuuuypy";

// Returns the character that shows the given code point: the font has the ASCII characters, Latin-1 letters lose
// their accents and other characters become '?'.
static char toDisplayChar(u32 codePoint)
{
    if (codePoint < 0x7F)
        return (char)codePoint;
    if (codePoint >= 0xC0 && codePoint <= 0xFF)
        return sLatin1ToAscii[codePoint - 0xC0];
    return '?';
}

// Reads the zero-terminated UTF-8 name at the given offset for display, at most maxLength characters. Returns its
// length.
static u32 readName(u32 offset, char* dst, u32 maxLength)
{
    u32 length = 0;
    u32 c;
    while (length < maxLength && (c = readUtf8(&offset, sData->blockSize)) != 0)
        dst[length++] = toDisplayChar(c);
    dst[length] = 0;
    return length;
}

// Returns the offset of the given item in the game's block.
static u32 getItemOffset(u32 item)
{
    const void* offsets = getDataPart(sData->itemOffsetsOffset);
    if (sData->itemOffsetShift)
        return ((const u16*)offsets)[item] << sData->itemOffsetShift;
    return ((const u32*)offsets)[item];
}

// Returns the offset of the end of the given item: the start of the next item, or the end of the block.
static u32 getItemEnd(u32 item)
{
    return item + 1 < sData->itemCount ? getItemOffset(item + 1) : sData->blockSize;
}

// Returns the flags of the given item, or 0 if they cannot be read.
static u32 getItemFlags(u32 item)
{
    u32 flags = 0;
    readWord(getItemOffset(item), &flags);
    return flags;
}

static u32 readItemName(u32 item, char* dst, u32 maxLength)
{
    return readName(getItemOffset(item) + 4, dst, maxLength);
}

// Returns the number of opcode words of the given cheat item and stores the offset of the first one in *offset. Returns
// 0 if the cheat has no opcodes or cannot be read (which sets sDatabaseError).
static u32 findCheatOpcodes(u32 item, u32* offset)
{
    u32 end = getItemEnd(item);
    *offset = getItemOffset(item) + 4;
    // The name and the note are followed by the number of opcode words, aligned to 4 bytes from the start of the block.
    if (!skipString(offset, end) || !skipString(offset, end))
        return 0;
    *offset = (*offset + 3) & ~3;
    u32 wordCount;
    if (!readWord(*offset, &wordCount))
        return 0;
    *offset += 4;
    if ((wordCount & 1) || *offset > end || wordCount > (end - *offset) / 4)
    {
        sDatabaseError = true;
        return 0;
    }
    return wordCount;
}

// Reads the opcodes of the given cheat item into dst, which has room for maxWords words. Returns the number of opcode
// words, OPCODES_DO_NOT_FIT if they do not fit, or 0 if the cheat has no opcodes or cannot be read (which sets
// sDatabaseError).
static u32 readCheatOpcodes(u32 item, u32* dst, u32 maxWords)
{
    u32 offset;
    u32 wordCount = findCheatOpcodes(item, &offset);
    if (wordCount > maxWords)
        return OPCODES_DO_NOT_FIT;
    for (u32 i = 0; i < wordCount; i++)
    {
        if (!readWord(offset + i * 4, &dst[i]))
            return 0;
    }
    return wordCount;
}

// Enable bits: one per database item, followed by one per extra cheat (index itemCount + extra cheat index).
static bool isEnabled(u32 index)
{
    const u8* bits = (const u8*)getDataPart(sData->enabledBitsOffset);
    return (bits[index >> 3] >> (index & 7)) & 1;
}

// Returns the size of the given cheat in the cheat list: its length and its opcodes.
static u32 getCheatSize(u32 index)
{
    if (index < sData->itemCount)
    {
        u32 offset;
        return 4 + findCheatOpcodes(index, &offset) * 4;
    }
    const u8* extraCheat = (const u8*)getDataPart(sData->extraCheatsOffset);
    for (u32 i = sData->itemCount; i < index; i++)
        extraCheat += 4 + ((const pload_cheat_t*)extraCheat)->length;
    return 4 + ((const pload_cheat_t*)extraCheat)->length;
}

// Turns the given cheat on or off. The size of all enabled cheats follows.
static void setEnabled(u32 index, bool enabled)
{
    if (isEnabled(index) == enabled)
        return;
    u8* bits = (u8*)getDataPart(sData->enabledBitsOffset);
    bits[index >> 3] ^= 1 << (index & 7);
    u32 size = getCheatSize(index);
    u32* total = &sData->enabledCheatsSize;
    if (enabled)
        *total += size;
    else
        *total -= size < *total ? size : *total; // the size may have been smaller, if the cheat could not be read
}

static void disableAllCheats(void)
{
    memset(getDataPart(sData->enabledBitsOffset), 0, (sData->itemCount + sData->extraCheatCount + 7) >> 3);
    sData->enabledCheatsSize = 0;
}

// ---- Cheat list ----

// Cheat preprocessing, the same as in arm7/source/loader/CheatPreprocessor.cpp: some cheats contain hacks that modify
// the cheat engine of other cheat devices. They are replaced by the equivalent features of the Pico Loader engine.

static int findOpcode(const pload_cheat_opcode_t* opcodes, int start, int count, u32 a, u32 b)
{
    for (int i = start; i < count; i++)
    {
        if (opcodes[i].a == a && opcodes[i].b == b)
            return i;
    }
    return -1;
}

static void setNop(pload_cheat_opcode_t* opcode)
{
    opcode->a = 0xD4000000;
    opcode->b = 0;
}

// Replaces the hack that starts with the opcode (startA, startB) and ends with (endA, endB) with nops, and modifies
// the first opcode in between whose first word is opcodeA.
static void patchHack(pload_cheat_opcode_t* opcodes, int count, u32 startA, u32 startB, u32 endA, u32 endB,
    u32 opcodeA, u32 orValue, u32 subtractValue)
{
    int start = findOpcode(opcodes, 0, count, startA, startB);
    if (start < 0)
        return;
    setNop(&opcodes[start++]);
    int end = findOpcode(opcodes, start, count, endA, endB);
    int searchEnd = end < 0 ? count : end;
    for (int i = start; i < searchEnd; i++)
    {
        if (opcodes[i].a == opcodeA)
        {
            opcodes[i].a = (opcodes[i].a | orValue) - subtractValue;
            break;
        }
    }
    if (end >= 0)
        setNop(&opcodes[end]);
}

static void preprocessCheat(pload_cheat_opcode_t* opcodes, int count)
{
    // Hacks that modify the 0xD4 handler, replaced by the custom data operations of the cheat engine.
    patchHack(opcodes, count, 0x023FE424, 0xE1833004, 0x023FE424, 0xE0833004, 0xD4000000, 1, 0);
    patchHack(opcodes, count, 0x023FE424, 0xE0033004, 0x023FE424, 0xE0833004, 0xD4000000, 2, 0);
    patchHack(opcodes, count, 0x023FE424, 0xE0833004, 0x023FE424, 0xE0833004, 0xD4000000, 0, 0);
    int dbFix = findOpcode(opcodes, 0, count, 0x023FE4D8, 0x0A000003);
    if (dbFix >= 0)
        setNop(&opcodes[dbFix]);
    // Assembly cheats written for the Action Replay DS: the 0x0E code becomes 0xC2 in ARM mode.
    patchHack(opcodes, count, 0x023FE074, 0x012FFF11, 0x023FE074, 0xE3520003, 0xE0000000, 0, 0x1E000000);
}

// Writes the enabled cheats to the cheat list after the marker, up to the resident part, and sets the new number of
// cheats. The cheats of the locked values come first: the parasite made room for them in any case, and it finds them
// through their number in the resident part. If the state of the cheat search cannot be read, the cheats of the locked
// values stay as they are. The cheat engine only runs the marker while the menu is open. Returns false if not all
// enabled cheats fit in the list; read errors set sDatabaseError.
static bool updateActiveCheats(void)
{
    cheat_menu_list_header_t* list = sResident->list;
    u8* cheats = (u8*)(list + 1);
    u32 capacity = list->marker[5] - sizeof(*list);
    u32 used = 0;
    u32 count = 0;
    bool allFit = true;
    if (loadSearch())
    {
        used = cheatSearch_writeLockCheats(&sSearch, cheats, capacity, &count);
        sResident->lockCheatCount = count;
        // The parasite reads the number after a soft reset, on the arm7.
        cheatmenu_cleanDataCache(&sResident->lockCheatCount, sizeof(sResident->lockCheatCount));
    }
    else
    {
        count = sResident->lockCheatCount;
        used = count * CHEAT_SEARCH_LOCK_CHEAT_SIZE;
    }
    for (u32 item = 0; item < sData->itemCount; item++)
    {
        if (!isEnabled(item))
            continue;
        pload_cheat_t* cheat = (pload_cheat_t*)(cheats + used);
        u32 maxWords = capacity - used >= 4 ? (capacity - used - 4) / 4 : 0;
        u32 wordCount = readCheatOpcodes(item, (u32*)cheat->opcodes, maxWords);
        if (wordCount == OPCODES_DO_NOT_FIT)
        {
            allFit = false;
            continue;
        }
        // A cheat without opcodes has nothing to run.
        if (wordCount == 0)
            continue;
        cheat->length = wordCount * 4;
        preprocessCheat(cheat->opcodes, wordCount / 2);
        used += 4 + cheat->length;
        count++;
    }

    // The extra cheats are stored in the cheat menu data, already preprocessed.
    const u8* extraCheat = (const u8*)getDataPart(sData->extraCheatsOffset);
    for (u32 i = 0; i < sData->extraCheatCount; i++)
    {
        u32 size = 4 + ((const pload_cheat_t*)extraCheat)->length;
        if (isEnabled(sData->itemCount + i))
        {
            if (size <= capacity - used)
            {
                memcpy(cheats + used, extraCheat, size);
                used += size;
                count++;
            }
            else
            {
                allFit = false;
            }
        }
        extraCheat += size;
    }

    // The cheat engine runs on the arm7, which does not see the data cache of the arm9.
    cheatmenu_cleanDataCache(cheats, used);
    // The marker stays the first cheat.
    sNumberOfCheats = 1 + count;
    return allFit;
}

// ---- List ----

static u32 getEntryCount(void)
{
    return sInFolder ? sFolderChildCount : sData->rootCount + sData->extraCheatCount;
}

static bool hasScrollbar(void)
{
    return getEntryCount() > LIST_VISIBLE_ROWS;
}

// Returns the item of the given entry of the current list, or itemCount + its index for an extra cheat.
static u32 getEntryItem(u32 entry)
{
    if (sInFolder)
        return sFolderItem + 1 + entry;
    if (entry < sData->rootCount)
        return ((const u16*)getDataPart(sData->rootItemsOffset))[entry];
    return sData->itemCount + entry - sData->rootCount;
}

static void getExtraCheatName(u32 extraIndex, char* dst)
{
    static const char sPrefix[] = "Launcher cheat ";
    memcpy(dst, sPrefix, sizeof(sPrefix) - 1);
    formatNumber(dst + sizeof(sPrefix) - 1, extraIndex + 1);
}

static u32 countEnabledInFolder(u32 folderItem, u32 childCount)
{
    u32 count = 0;
    for (u32 i = 0; i < childCount; i++)
        count += isEnabled(folderItem + 1 + i);
    return count;
}

static void loadRow(row_t* row, u32 entry)
{
    row->item = getEntryItem(entry);
    row->enabledInFolder = 0;
    if (row->item >= sData->itemCount)
    {
        row->type = ENTRY_EXTRA_CHEAT;
        getExtraCheatName(row->item - sData->itemCount, row->name);
        return;
    }
    u32 flags = getItemFlags(row->item);
    row->type = (flags & ITEM_FLAG_FOLDER) ? ENTRY_FOLDER : ENTRY_CHEAT;
    if (row->type == ENTRY_FOLDER)
        row->enabledInFolder = countEnabledInFolder(row->item, flags & ITEM_SIZE_MASK) != 0;
    readItemName(row->item, row->name, ROW_TEXT_LENGTH);
}

// Makes sRows hold the rows that can be visible. When the list scrolls, the rows that stay are moved instead of being
// read again.
static void updateRows(void)
{
    int first = (int)sListTop - 1;
    if (sRowsValid && sRowsFirst == first)
        return;
    int move = sRowsValid ? first - sRowsFirst : LIST_ROW_CACHE_SIZE;
    int entryCount = getEntryCount();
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

// Reads the full name of the selected entry when the selection changed.
static void updateSelectedName(void)
{
    if (sSelectedNameCursor == sCursor + 1)
        return;
    sSelectedNameCursor = sCursor + 1;
    resetMarquee();
    sSelectedName[0] = 0;
    if (getEntryCount() != 0)
    {
        u32 item = getEntryItem(sCursor);
        if (item >= sData->itemCount)
            getExtraCheatName(item - sData->itemCount, sSelectedName);
        else
            readItemName(item, sSelectedName, SELECTED_NAME_LENGTH);
    }
    sSelectedScrollLength = menuUi_getScrollLength(sSelectedName, SELECTED_NAME_WIDTH, NAME_SPRITES);
}

// Advances the scrolling of a name that is back at its start after length pixels, where it pauses.
static void stepMarquee(u32* timer, u32* offset, u32 length)
{
    if (length == 0 || (*offset == 0 && ++*timer < MARQUEE_PAUSE))
        return;
    *timer = 0;
    if (++*offset == length)
        *offset = 0;
}

// Scrolls the names of the list that do not fit: the selected name in its row, and the name of the open folder in the
// header.
static void updateMarquee(void)
{
    if (sDescriptionOpen || sSearchScreen != SEARCH_CLOSED)
        return;
    stepMarquee(&sMarqueeTimer, &sMarqueeOffset, sSelectedScrollLength);
    if (sInFolder)
        stepMarquee(&sFolderMarqueeTimer, &sFolderMarqueeOffset, sFolderScrollLength);
}

// ---- Selection animation ----

// Moves value towards target: by half of the distance while it is long, then at the animation speed, so that holding
// a direction key moves at a constant speed.
static int approach(int value, int target)
{
    int distance = target - value;
    int length = distance < 0 ? -distance : distance;
    int step = length > 16 ? length >> 1 : ANIMATION_SPEED;
    if (step > length)
        step = length;
    return value + (distance < 0 ? -step : step);
}

// Returns the height of the top of the given row of the card.
static inline u32 getRowY(u32 row)
{
    return FIRST_ROW_Y + row * ROW_HEIGHT;
}

static int getCursorBarY(void)
{
    return getRowY(sCursor - sListTop);
}

// Returns the height of the thumb of the scrollbar next to the given number of rows, at the position from 0 to last.
static int getThumbY(u32 rows, u32 position, u32 last)
{
    u32 range = rows * ROW_HEIGHT - THUMB_HEIGHT;
    return FIRST_ROW_Y + (last != 0 ? divide(range * position, last) : 0);
}

static int getListThumbY(void)
{
    return getThumbY(LIST_VISIBLE_ROWS, sCursor, getEntryCount() - 1);
}

// Starts the animation of a new list, without movement of the bar.
static void resetSelectionAnimation(void)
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

// Returns the horizontal shift in pixels of the row of the given entry.
static u32 getEntryShift(u32 entry)
{
    if (entry == sFocusEntry)
        return sFocusShift;
    if (entry == sUnfocusEntry)
        return sUnfocusShift;
    return 0;
}

// ---- Navigation ----

// Selects the given entry, limited to the list, and scrolls the list to show it.
static void setCursor(int cursor)
{
    u32 entryCount = getEntryCount();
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

// Moves the cursor by the given number of entries. Single steps wrap around at the ends of the list.
static void moveCursor(int move)
{
    int cursor = (int)sCursor + move;
    int entryCount = getEntryCount();
    if (move == -1 && cursor < 0)
        cursor = entryCount - 1;
    else if (move == 1 && cursor >= entryCount)
        cursor = 0;
    setCursor(cursor);
}

static void openFolder(u32 folderItem)
{
    u32 flags = getItemFlags(folderItem);
    sRootCursor = sCursor;
    sRootTop = sListTop;
    sInFolder = true;
    sFolderItem = folderItem;
    sFolderChildCount = flags & ITEM_SIZE_MASK;
    sFolderOneOnly = (flags >> 24) == ITEM_ONE_ONLY_FOLDER;
    readItemName(folderItem, sFolderName, SELECTED_NAME_LENGTH);
    sFolderMarqueeTimer = 0;
    sFolderMarqueeOffset = 0;
    // The room of the name does not change with the position, which is at most "<count>/<count>".
    char position[POSITION_LENGTH + 1];
    u32 length = formatPosition(position, sFolderChildCount, sFolderChildCount);
    for (u32 i = 0; i < length; i++)
    {
        if (position[i] != '/')
            position[i] = '0'; // no digit is wider
    }
    sFolderNameRight = HEADER_RIGHT - menuUi_getTextWidth(position) - HEADER_GAP;
    sFolderScrollLength = menuUi_getScrollLength(sFolderName, sFolderNameRight - FOLDER_NAME_X,
        HEADER_TEXT_SPRITES - 1 - length);
    sCursor = 0;
    sListTop = 0;
    sRowsValid = false;
    sSelectedNameCursor = 0;
    resetSelectionAnimation();
}

static void closeFolder(void)
{
    sInFolder = false;
    sCursor = sRootCursor;
    sListTop = sRootTop;
    sRowsValid = false;
    sSelectedNameCursor = 0;
    resetSelectionAnimation();
}

// Opens the selected folder, or turns the selected cheat on or off. In a folder where at most one cheat can be on,
// turning a cheat on turns the others off.
static void toggleEntry(void)
{
    if (getEntryCount() == 0)
        return;
    u32 item = getEntryItem(sCursor);
    if (item < sData->itemCount && (getItemFlags(item) & ITEM_FLAG_FOLDER))
    {
        openFolder(item);
        return;
    }
    bool enable = !isEnabled(item);
    if (enable && sInFolder && sFolderOneOnly)
    {
        for (u32 i = 0; i < sFolderChildCount; i++)
            setEnabled(sFolderItem + 1 + i, false);
    }
    setEnabled(item, enable);
    sChanged = true;
}

// Turns off all cheats of the open folder, or all cheats when no folder is open.
static void disableAll(void)
{
    if (sInFolder)
    {
        for (u32 i = 0; i < sFolderChildCount; i++)
            setEnabled(sFolderItem + 1 + i, false);
    }
    else
    {
        disableAllCheats();
    }
    // The folder rows show whether a cheat in them is on, so they are read again.
    sRowsValid = false;
    sChanged = true;
    showMessage(sInFolder ? "All cheats in this folder off" : "All cheats off");
}

// ---- Description ----

// The note of the selected entry stays on the sd card: only the visible rows are kept in memory. All reads stay within
// the note and take place before drawing.

// Returns the next character of the note at *offset as it is drawn: '\n' for a line break (LF, CR or CR LF), a space
// for other control characters, and 0 at the end of the note.
static char readDescriptionChar(u32* offset)
{
    u32 c = readUtf8(offset, sDescriptionEnd);
    if (c == '\r')
    {
        u32 next = *offset;
        if (readUtf8(&next, sDescriptionEnd) == '\n')
            *offset = next;
        return '\n';
    }
    if (c == '\n' || c == 0)
        return (char)c;
    if (c < 0x20 || c == 0x7F)
        return ' ';
    return toDisplayChar(c);
}

// Reads the row of the note that starts at offset into row and returns the offset of the next row. Words that do not
// fit wrap to the next row; a word longer than a row is split.
static u32 readDescriptionRow(u32 offset, char* row)
{
    u32 length = 0;
    u32 width = 0;
    u32 sprites = 0;
    u32 spaceLength = 0;
    u32 afterSpace = 0;
    while (offset < sDescriptionEnd)
    {
        u32 next = offset;
        char c = readDescriptionChar(&next);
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
                    c = readDescriptionChar(&next);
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

// Returns whether the note has visible characters from offset on.
static bool hasDescriptionText(u32 offset)
{
    char c;
    while ((c = readDescriptionChar(&offset)) != 0)
    {
        if (c != ' ' && c != '\n')
            return true;
    }
    return false;
}

// Splits the selected name into the rows of the description view. Names wrap between words, and a word longer than a
// row is split. The last row holds more than it can show if the name does not fit, so it is drawn with an ellipsis.
static void loadDescriptionName(void)
{
    memset(sDescriptionNameRows, 0, sizeof(sDescriptionNameRows));
    const char* name = sSelectedName;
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
        memcpy(sDescriptionNameRows[row++], name, length);
        name += length;
        while (*name == ' ')
            name++;
    }
    sDescriptionNameRowCount = row != 0 ? row : 1;
}

// Returns how many rows of the note are visible.
static u32 getVisibleDescriptionRows(void)
{
    return DESCRIPTION_ROWS + 1 - sDescriptionNameRowCount;
}

static u32 getLastDescriptionTop(void)
{
    u32 visible = getVisibleDescriptionRows();
    return sDescriptionRowCount > visible ? sDescriptionRowCount - visible : 0;
}

// Finds the rows of the note between sDescriptionStart and sDescriptionEnd, without empty rows at the end.
static void loadDescriptionLayout(void)
{
    char row[ROW_TEXT_LENGTH + 1];
    u32 offset = sDescriptionStart;
    u32 count = 0;
    sDescriptionRowCount = 0;
    while (count < DESCRIPTION_MAX_ROWS && offset < sDescriptionEnd && !sDatabaseError)
    {
        if (offset - sDescriptionStart > 0xFFFF)
            break;
        sDescriptionRowOffsets[count++] = offset - sDescriptionStart;
        offset = readDescriptionRow(offset, row);
        if (row[0] != 0)
            sDescriptionRowCount = count;
    }
    sDescriptionCut = !sDatabaseError && hasDescriptionText(offset);
}

// Reads the visible rows of the note, from sDescriptionTop on.
static void loadDescriptionRows(void)
{
    memset(sDescriptionRows, 0, sizeof(sDescriptionRows));
    u32 visible = getVisibleDescriptionRows();
    for (u32 i = 0; i < visible && sDescriptionTop + i < sDescriptionRowCount && !sDatabaseError; i++)
        readDescriptionRow(sDescriptionStart + sDescriptionRowOffsets[sDescriptionTop + i], sDescriptionRows[i]);

    if (sDescriptionCut && sDescriptionTop == getLastDescriptionTop())
    {
        char* last = sDescriptionRows[visible - 1];
        memcpy(&last[stringLength(last)], SYMBOL_ELLIPSIS, 2);
    }

    const char* message = NULL;
    if (sDatabaseError)
    {
        // The error is shown here instead of on the status row, which the description covers.
        message = "Error reading description.";
        sDatabaseError = false;
        memset(sDescriptionRows, 0, sizeof(sDescriptionRows));
        sDescriptionRowCount = 0;
        sDescriptionTop = 0;
    }
    else if (sDescriptionRowCount == 0)
    {
        message = "No description available.";
    }
    if (message)
        memcpy(sDescriptionRows[0], message, stringLength(message));
}

// Scrolls the note so that it starts at the given row, limited to its rows.
static void scrollDescription(int top)
{
    int last = getLastDescriptionTop();
    if (top > last)
        top = last;
    if (top < 0)
        top = 0;
    if (top == (int)sDescriptionTop)
        return;
    sDescriptionTop = top;
    loadDescriptionRows();
}

// Opens the description view with the note of the selected entry.
static void openDescription(void)
{
    if (getEntryCount() == 0)
        return;
    sDescriptionOpen = true;
    sDescriptionStart = 0;
    sDescriptionEnd = 0;
    loadDescriptionName();
    // An item starts with its flags, its name and its note. Extra cheats have no note.
    u32 item = getEntryItem(sCursor);
    if (item < sData->itemCount)
    {
        u32 offset = getItemOffset(item);
        u32 end = getItemEnd(item);
        if (offset >= end || end > sData->blockSize)
        {
            sDatabaseError = true;
        }
        else
        {
            offset += 4;
            if (skipString(&offset, end))
            {
                sDescriptionStart = offset;
                if (skipString(&offset, end))
                    sDescriptionEnd = offset - 1;
            }
        }
    }
    sDescriptionTop = 0;
    loadDescriptionLayout();
    loadDescriptionRows();
}

static void closeDescription(void)
{
    sDescriptionOpen = false;
}

// ---- Drawing ----

// Writes the position of the cursor in a list to the end of the header. Returns the position of its start.
static u32 putPosition(text_row_t* row, u32 number, u32 count)
{
    char position[POSITION_LENGTH + 1];
    formatPosition(position, number, count);
    return menuUi_putTextRight(row, HEADER_RIGHT, position, COLOR_HEADER_TEXT);
}

// The header shows the title, or the name of the open folder, and the position of the cursor in the list.
static void drawListHeader(text_row_t* row)
{
    u32 entryCount = getEntryCount();
    u32 right = entryCount != 0 ? putPosition(row, sCursor + 1, entryCount) - HEADER_GAP : HEADER_RIGHT;
    if (sInFolder)
    {
        menuUi_putText(row, HEADER_LEFT, SYMBOL_FOLDER, HEADER_RIGHT, COLOR_HEADER_TEXT);
        menuUi_putScrollingText(row, FOLDER_NAME_X, sFolderNameRight, sFolderName, sFolderMarqueeOffset,
            COLOR_HEADER_WHITE);
        return;
    }
    u32 x = menuUi_putTitle(row, TITLE_CHEAT_MENU);
    menuUi_putText(row, x + HEADER_GAP, "By Esentasse", right, COLOR_HEADER_SIGNATURE);
}

// ---- Cheat search screens ----

// Returns the size of the values of the current search, or the size for the next search if none is running.
static u32 getSearchSize(void)
{
    return sSearch.valueSize != 0 ? sSearch.valueSize : sSearch.settingSize;
}

static bool canListResults(void)
{
    return sSearch.valueSize != 0 && sSearch.resultCount != 0 && sSearch.resultCount <= CHEAT_SEARCH_MAX_LISTED;
}

// Returns the height of the given option: the settings come first, and the actions follow after a line.
static u32 getOptionY(u32 option)
{
    return getRowY(option) + (option < OPTION_SEARCH ? 0 : OPTION_LINE_HEIGHT);
}

// Returns the current value of the given result in the memory of the game.
static u32 readResultValue(u32 address)
{
    return cheatSearch_readValue((const u8*)CHEAT_SEARCH_MEMORY_START, address - CHEAT_SEARCH_MEMORY_START,
        sSearch.valueSize);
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

// Returns the given row of the text that tells what to do next, on the screen with the settings of the search.
static const char* getSearchHint(u32 row)
{
    if (sSearch.valueSize == 0)
    {
        switch (row)
        {
            case 0:
                return sSearch.settingCompare == CHEAT_SEARCH_UNKNOWN ? "1. Search without knowing the value." :
                    "1. Search for the value in the game.";
            case 1:     return "2. Let it change in the game.";
            default:    return "3. Search again until few are left.";
        }
    }
    if (sSearch.resultCount == 0)
        return row == 0 ? "No results are left." : (row == 1 ? "Start a new search." : "");
    if (sSearch.resultCount > CHEAT_SEARCH_MAX_LISTED)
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

// Returns the keys that can be used on the open screen of the cheat search.
static const char* getSearchKeys(void)
{
    if (sSearchScreen == SEARCH_RESULTS)
    {
        if (sEditing)
            return KEY_ICON_LEFT_RIGHT "Digit" KEY_ICON_UP_DOWN "Change" KEY_ICON_A "Write" KEY_ICON_B "Back";
        return cheatSearch_findLock(&sSearch, sSearch.results[sResultCursor]) >= 0 ?
            KEY_ICON_A "Edit" KEY_ICON_START "Unlock" KEY_ICON_B "Back" :
            KEY_ICON_A "Edit" KEY_ICON_START "Lock" KEY_ICON_B "Back";
    }
    if (sEditing)
        return KEY_ICON_LEFT_RIGHT "Digit" KEY_ICON_UP_DOWN "Change" KEY_ICON_A "OK" KEY_ICON_B "Back";
    if (sOptionCursor == OPTION_SIZE || sOptionCursor == OPTION_COMPARE)
        return KEY_ICON_UP_DOWN "Move" KEY_ICON_LEFT_RIGHT "Change" KEY_ICON_B "Back";
    return KEY_ICON_UP_DOWN "Move" KEY_ICON_A "Select" KEY_ICON_B "Back";
}

// Returns the position of the first digit of the edited number.
static u32 getEditorX(void)
{
    u32 width = sEditDigitCount * DIGIT_WIDTH;
    return sSearchScreen == SEARCH_RESULTS ? RESULT_VALUE_RIGHT - width :
        (OPTION_CHOICE_LEFT + OPTION_CHOICE_RIGHT - width) >> 1;
}

// Returns the height of the row with the edited number, which is the selected row.
static u32 getEditorY(void)
{
    return sSearchScreen == SEARCH_RESULTS ? getRowY(RESULT_FIRST_ROW + sResultCursor - sResultTop) :
        getOptionY(sOptionCursor);
}

// Writes the digits of the edited number. The selected digit is yellow.
static void putEditor(text_row_t* row)
{
    u32 x = getEditorX();
    for (u32 i = 0; i < sEditDigitCount; i++)
    {
        char digit[2] = { '0' + sEditDigits[i], 0 };
        menuUi_putDigits(row, x + i * DIGIT_WIDTH, digit, DIGIT_WIDTH, i == sEditPosition ? COLOR_YELLOW : COLOR_WHITE);
    }
}

// Writes the value of an option in the middle between the arrows.
static void putOptionValue(text_row_t* row, const char* value, u32 color)
{
    u32 x = (OPTION_CHOICE_LEFT + OPTION_CHOICE_RIGHT - menuUi_getTextWidth(value)) >> 1;
    menuUi_putText(row, x, value, OPTION_CHOICE_RIGHT, color);
}

// Writes the value of an option that Left and Right change, between arrows if it can be changed.
static void putChoice(text_row_t* row, const char* name, bool changeable)
{
    putOptionValue(row, name, changeable ? COLOR_CYAN : COLOR_DISABLED);
    if (changeable)
    {
        menuUi_putText(row, OPTION_CHOICE_LEFT, SYMBOL_LEFT, OPTION_CHOICE_RIGHT, COLOR_DIM);
        menuUi_putTextRight(row, OPTION_CHOICE_RIGHT, SYMBOL_RIGHT, COLOR_DIM);
    }
}

// Draws an option. Options that cannot be used at the moment are dark, and the search itself stands out.
static void drawOption(u32 option)
{
    text_row_t row;
    menuUi_beginRow(&row, getOptionY(option) + ROW_TEXT_OFFSET, option == sOptionCursor);
    bool started = sSearch.valueSize != 0;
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
            putChoice(&row, getCompareName(sSearch.settingCompare), true);
            break;
        case OPTION_VALUE:
            label = "Value";
            enabled = cheatSearch_usesValue(sSearch.settingCompare);
            if (sEditing)
            {
                putEditor(&row);
            }
            else
            {
                formatNumber(number, sSearch.settingValue);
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
            enabled = sSearch.lockCount != 0;
            if (enabled)
            {
                static const char sUnit[] = " locked";
                u32 length = formatNumber(number, sSearch.lockCount);
                memcpy(&number[length], sUnit, sizeof(sUnit));
                putOptionValue(&row, number, COLOR_GREEN);
            }
            break;
    }
    menuUi_putText(&row, OPTION_X, label, OPTION_CHOICE_LEFT, enabled ? color : COLOR_DISABLED);
    menuUi_endRow(&row);
}

static void drawLine(int y)
{
    text_row_t row;
    menuUi_beginRow(&row, y, false);
    menuUi_putLine(&row);
    menuUi_endRow(&row);
}

static void drawOptions(void)
{
    for (u32 option = 0; option < OPTION_COUNT; option++)
    {
        if (option == OPTION_SEARCH)
            drawLine(getOptionY(option) - (OPTION_LINE_HEIGHT + 1) / 2);
        drawOption(option);
    }
    drawLine(getOptionY(OPTION_COUNT) + OPTION_LINE_HEIGHT / 2);
    for (u32 i = 0; i < SEARCH_HINT_ROWS; i++)
    {
        text_row_t row;
        menuUi_beginRow(&row, SEARCH_HINT_FIRST_Y + i * SEARCH_HINT_ROW_HEIGHT, false);
        menuUi_putText(&row, OPTION_X, getSearchHint(i), CONTENT_RIGHT, COLOR_TEXT);
        menuUi_endRow(&row);
    }
}

// Draws the given result: its address, its current value and whether it is locked.
static void drawResult(u32 entry, int textY)
{
    u32 address = sSearch.results[entry];
    bool selected = entry == sResultCursor;
    text_row_t row;
    menuUi_beginRow(&row, textY, selected);
    char text[MAX_DIGITS + 1];
    formatHex(text, address);
    menuUi_putDigits(&row, RESULT_ADDRESS_X, text, HEX_DIGIT_WIDTH, COLOR_TEXT);
    if (selected && sEditing)
    {
        putEditor(&row);
    }
    else
    {
        u32 length = formatNumber(text, readResultValue(address));
        menuUi_putDigits(&row, RESULT_VALUE_RIGHT - length * DIGIT_WIDTH, text, DIGIT_WIDTH, COLOR_WHITE);
    }
    if (cheatSearch_findLock(&sSearch, address) >= 0)
    {
        menuUi_putText(&row, RESULT_LOCK_X, SYMBOL_LOCK, CONTENT_RIGHT, COLOR_GREEN);
        menuUi_putText(&row, RESULT_LOCK_TEXT_X, "Locked", CONTENT_RIGHT, COLOR_GREEN);
    }
    menuUi_endRow(&row);
}

static void drawResults(void)
{
    text_row_t row;
    menuUi_beginRow(&row, getRowY(0) + ROW_TEXT_OFFSET, false);
    menuUi_putText(&row, RESULT_ADDRESS_X, "Address", CONTENT_RIGHT, COLOR_DIM);
    menuUi_putTextRight(&row, RESULT_VALUE_RIGHT, "Value", COLOR_DIM);
    menuUi_endRow(&row);
    for (u32 i = 0; i < RESULT_VISIBLE_ROWS && sResultTop + i < sSearch.resultCount; i++)
        drawResult(sResultTop + i, getRowY(RESULT_FIRST_ROW + i) + ROW_TEXT_OFFSET);
}

// The header shows the title and the number of results, or the position of the cursor in the results.
static void drawSearchHeader(text_row_t* row)
{
    if (sSearchScreen == SEARCH_RESULTS)
    {
        menuUi_putTitle(row, TITLE_RESULTS);
        putPosition(row, sResultCursor + 1, sSearch.resultCount);
        return;
    }
    menuUi_putTitle(row, TITLE_CHEAT_SEARCH);
    if (sSearch.valueSize != 0)
    {
        char text[MAX_DIGITS + 9];
        formatResultCount(text, sSearch.resultCount);
        menuUi_putTextRight(row, HEADER_RIGHT, text, COLOR_HEADER_TEXT);
    }
}

// ---- Cheat list and description ----

// Writes the keys of the list: what A does with the selected entry, how to leave the list, and the other screens.
static void putListKeys(text_row_t* row)
{
    bool hasEntries = getEntryCount() != 0;
    u32 x = FOOTER_LEFT;
    if (hasEntries)
    {
        bool folder = sRows[sCursor - sRowsFirst].type == ENTRY_FOLDER;
        x = menuUi_putKeys(row, x, folder ? KEY_ICON_A "Open" : KEY_ICON_A "On/Off", COLOR_TEXT) + FOOTER_KEY_GAP;
    }
    x = menuUi_putKeys(row, x, sInFolder ? KEY_ICON_B "Back" : KEY_ICON_B "Exit", COLOR_TEXT) + FOOTER_KEY_GAP;
    if (hasEntries)
        x = menuUi_putKeys(row, x, KEY_ICON_SELECT "Info", COLOR_TEXT) + FOOTER_KEY_GAP;
    if (hasCheatSearch())
        menuUi_putKeys(row, x, KEY_ICON_R "Find", COLOR_TEXT);
}

// Draws the given entry of the list, which must be in sRows, in the row at line y.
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
    else if (isEnabled(entryRow->item))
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
    int entryCount = getEntryCount();
    for (int i = -1; i <= LIST_VISIBLE_ROWS; i++)
    {
        int y = getRowY(0) + i * ROW_HEIGHT + sScrollOffset;
        int entry = (int)sListTop + i;
        // Skip the rows that are completely behind the header or the memory row.
        if (y + ROW_HEIGHT <= CARD_Y + 1 || y >= MEMORY_ROW_Y || entry < 0 || entry >= entryCount)
            continue;
        drawEntry(entry, y);
    }
}

// Writes the name and the value of a size in bytes from x on, or up to right if x is 0.
static void putSize(text_row_t* row, u32 x, u32 right, const char* name, u32 size, u32 color)
{
    char text[MAX_DIGITS + 3];
    u32 length = formatNumber(text, size);
    memcpy(&text[length], " B", 3);
    if (x == 0)
        x = right - menuUi_getTextWidth(name) - menuUi_getTextWidth(text);
    x = menuUi_putText(row, x, name, right, COLOR_DIM);
    menuUi_putText(row, x, text, right, color);
}

// Draws the memory row: how much of the room in the cheat list the enabled cheats and the cheats of the locked values
// take, how much is free, and the whole room. The row is yellow if the enabled cheats do not fit: some are then skipped
// when the menu is closed (see updateActiveCheats).
static void drawMemoryRow(void)
{
    u32 lockCount = sSearchLoaded ? sSearch.lockCount : sResident->lockCheatCount;
    u32 used = sData->enabledCheatsSize + lockCount * CHEAT_SEARCH_LOCK_CHEAT_SIZE;
    u32 max = sResident->list->marker[5] - sizeof(cheat_menu_list_header_t);
    bool fits = used <= max;
    u32 color = fits ? COLOR_WHITE : COLOR_YELLOW;
    text_row_t row;
    menuUi_beginMemoryRow(&row, used, max, fits ? COLOR_GREEN : COLOR_YELLOW);
    putSize(&row, MEMORY_USED_X, MEMORY_RIGHT, "Used ", used, color);
    putSize(&row, MEMORY_FREE_X, MEMORY_RIGHT, "Free ", fits ? max - used : 0, color);
    putSize(&row, 0, MEMORY_RIGHT, "Max ", max, COLOR_WHITE);
    menuUi_endRow(&row);
}

static void drawCenteredRow(const char* text, int textY, u32 color)
{
    text_row_t row;
    menuUi_beginRow(&row, textY, false);
    menuUi_putTextCentered(&row, text, color);
    menuUi_endRow(&row);
}

// Draws the text of a game without cheats. The parasite only installs the menu for it if the cheat search is available.
static void drawEmptyList(void)
{
    static const char sHint[] = "Press " KEY_ICON_R "for the cheat search";
    drawCenteredRow("No cheats for this game", EMPTY_LIST_FIRST_Y, COLOR_WHITE);
    text_row_t row;
    menuUi_beginRow(&row, EMPTY_LIST_SECOND_Y, false);
    menuUi_putKeys(&row, (SCREEN_WIDTH - menuUi_getKeysWidth(sHint)) >> 1, sHint, COLOR_TEXT);
    menuUi_endRow(&row);
}

// Draws the rows of the name, the line and the visible rows of the note.
static void drawDescription(void)
{
    int y = DESCRIPTION_FIRST_Y;
    for (u32 i = 0; i < sDescriptionNameRowCount; i++)
        drawCenteredRow(sDescriptionNameRows[i], y + i * DESCRIPTION_ROW_HEIGHT, COLOR_CYAN);
    y += (sDescriptionNameRowCount - 1) * DESCRIPTION_ROW_HEIGHT + DESCRIPTION_LINE_GAP;
    drawLine(y);
    y += DESCRIPTION_NOTE_GAP;
    for (u32 i = 0; i < getVisibleDescriptionRows(); i++)
        drawCenteredRow(sDescriptionRows[i], y + i * DESCRIPTION_ROW_HEIGHT, COLOR_WHITE);
}

// ---- Frame ----

// Draws the header of the open screen.
static void drawHeader(void)
{
    text_row_t row;
    menuUi_beginHeader(&row);
    if (sSearchScreen != SEARCH_CLOSED)
        drawSearchHeader(&row);
    else if (sDescriptionOpen)
        menuUi_putTitle(&row, TITLE_DESCRIPTION);
    else
        drawListHeader(&row);
    menuUi_endRow(&row);
}

// Draws the footer of the open screen: the current message or the keys of the screen, and in the corner the mode in
// which the console runs the game.
static void drawFooter(void)
{
    text_row_t row;
    menuUi_beginRow(&row, FOOTER_TEXT_Y, false);
    menuUi_putTextRight(&row, FOOTER_RIGHT, sResident->dsiMode ? "DSi" : "DS", COLOR_DISABLED);
    if (sMessage)
        menuUi_putTextCentered(&row, sMessage, COLOR_YELLOW);
    else if (sSearchScreen != SEARCH_CLOSED)
        menuUi_putKeys(&row, FOOTER_LEFT, getSearchKeys(), COLOR_TEXT);
    else if (sDescriptionOpen)
        menuUi_putKeys(&row, FOOTER_LEFT, getLastDescriptionTop() != 0 ? KEY_ICON_UP_DOWN "Scroll" KEY_ICON_B "Back" :
            KEY_ICON_B "Back", COLOR_TEXT);
    else
        putListKeys(&row);
    menuUi_endRow(&row);
}

// Returns whether the open screen is the list, with at least one entry or in a folder.
static bool isListOpen(void)
{
    return sSearchScreen == SEARCH_CLOSED && !sDescriptionOpen && (sInFolder || getEntryCount() != 0);
}

// Places the selection bar behind the selected row and the thumb of the scrollbar, or hides them.
static void drawSelection(void)
{
    if (sSearchScreen != SEARCH_CLOSED)
    {
        menuUi_setBar(true, getEditorY());
        menuUi_setThumb(false, 0);
    }
    else if (sDescriptionOpen)
    {
        u32 last = getLastDescriptionTop();
        menuUi_setBar(false, 0);
        menuUi_setThumb(last != 0, getThumbY(CARD_ROWS, sDescriptionTop, last));
    }
    else
    {
        menuUi_setBar(getEntryCount() != 0, sBarY);
        menuUi_setThumb(hasScrollbar(), sThumbY);
    }
}

// Draws one frame of the menu. Must be called in vblank, see menuUi.h.
static void drawFrame(void)
{
    menuUi_beginFrame();
    drawSelection();
    drawHeader();
    menuUi_showMemoryRow(isListOpen());
    if (sSearchScreen == SEARCH_OPTIONS)
        drawOptions();
    else if (sSearchScreen == SEARCH_RESULTS)
        drawResults();
    else if (sDescriptionOpen)
        drawDescription();
    else if (!isListOpen())
        drawEmptyList();
    else
    {
        drawList();
        drawMemoryRow();
    }
    drawFooter();
}

// ---- Search progress ----

static void drawSearchProgress(u32 percent)
{
    static const char sPrefix[] = "Searching... ";
    char text[sizeof(sPrefix) + MAX_DIGITS + 1];
    memcpy(text, sPrefix, sizeof(sPrefix) - 1);
    u32 length = sizeof(sPrefix) - 1 + formatNumber(&text[sizeof(sPrefix) - 1], percent);
    text[length++] = '%';
    text[length] = 0;
    menuUi_drawProgress(text, percent);
}

// Shows the header and the progress of a search, which does not present frames.
static void startSearchProgress(void)
{
    menuUi_beginFrame();
    menuUi_setBar(false, 0);
    menuUi_setThumb(false, 0);
    drawHeader();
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

// ---- Main loop ----

// Advances the animations by one frame and draws the menu in the next vblank. Also used by the loops that wait for
// something, so that the menu stays on screen.
static void presentFrame(void)
{
    updateMarquee();
    updateSelectionAnimation();
    if (sMessageTimer != 0 && --sMessageTimer == 0)
        sMessage = 0;
    // The previous frame was finished before vblank, so this is the next vblank. Not waiting for its start avoids
    // losing a frame when the work for this frame took a few lines.
    while (REG_VCOUNT < 192 || REG_VCOUNT > 262 - VBLANK_DRAW_LINES);
    drawFrame();
}

// Shows a message until it disappears. Used after the menu was closed, when there is nothing left to do.
static void showMessageAndWait(const char* message)
{
    showMessage(message);
    while (sMessageTimer != 0)
        presentFrame();
}

// Returns the direction keys to act on in this frame: the ones just pressed and, while they are held, the held ones
// after REPEAT_DELAY frames and then every REPEAT_RATE frames. Keys that were already held when the menu opened do not
// repeat until they are pressed again.
static u32 getRepeatedDirections(u32 keys, u32 pressed)
{
    if (pressed & KEY_DIRECTIONS)
    {
        sRepeatTimer = REPEAT_DELAY;
        return pressed & KEY_DIRECTIONS;
    }
    u32 held = keys & KEY_DIRECTIONS;
    if (held == 0 || sRepeatTimer == 0 || --sRepeatTimer != 0)
        return 0;
    sRepeatTimer = REPEAT_RATE;
    return held;
}

// Starts editing the given number, which must fit in the given size in bytes, with its last digit selected.
static void startEditing(u32 value, u32 size)
{
    sEditing = true;
    sEditDigitCount = size == 1 ? 3 : (size == 2 ? 5 : MAX_DIGITS);
    sEditPosition = sEditDigitCount - 1;
    for (u32 i = 0; i < sEditDigitCount; i++)
    {
        u32 power = sPowersOfTen[MAX_DIGITS - sEditDigitCount + i];
        u32 digit = 0;
        while (value >= power)
        {
            value -= power;
            digit++;
        }
        sEditDigits[i] = digit;
    }
}

// Returns the edited number, limited to the largest value of the given size in bytes.
static u32 getEditedValue(u32 size)
{
    u32 max = cheatSearch_getMaxValue(size);
    u32 value = 0;
    for (u32 i = 0; i < sEditDigitCount; i++)
    {
        // Ten digits can exceed 32 bits.
        if (value > 429496729 || (value == 429496729 && sEditDigits[i] > 5))
            return max;
        value = value * 10 + sEditDigits[i];
    }
    return value > max ? max : value;
}

// Handles the keys while a number is edited: Left and Right select a digit, Up and Down change it, A confirms the
// number and B cancels the change.
static u32 handleEditKeys(u32 keys, u32 pressed)
{
    if (pressed & (KEY_A | KEY_B))
    {
        sEditing = false;
        return (pressed & KEY_A) ? EDIT_CONFIRMED : EDIT_CANCELLED;
    }
    u32 directions = getRepeatedDirections(keys, pressed);
    u8* digit = &sEditDigits[sEditPosition];
    if ((directions & KEY_LEFT) && sEditPosition > 0)
        sEditPosition--;
    else if ((directions & KEY_RIGHT) && sEditPosition + 1 < sEditDigitCount)
        sEditPosition++;
    else if (directions & KEY_UP)
        *digit = *digit == 9 ? 0 : *digit + 1;
    else if (directions & KEY_DOWN)
        *digit = *digit == 0 ? 9 : *digit - 1;
    return EDIT_CONTINUE;
}

// Writes a value to the memory of the game. The cheat engine on the arm7 does not see the data cache of the arm9.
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

static void openSearch(void)
{
    if (!hasCheatSearch())
    {
        showMessage("Cheat search not available");
        return;
    }
    if (!loadSearch())
    {
        showMessage("Error reading the sd card");
        return;
    }
    sSearchScreen = SEARCH_OPTIONS;
    sEditing = false;
    sOptionCursor = sSearch.valueSize != 0 ? OPTION_COMPARE : OPTION_SIZE;
}

// Returns to the list. The settings are saved for the next time.
static void closeSearch(void)
{
    sSearchScreen = SEARCH_CLOSED;
    sEditing = false;
    saveSearch();
    resetSelectionAnimation();
}

// Selects the next or the previous size of the values, before the first search.
static void changeSize(int direction)
{
    if (sSearch.valueSize != 0)
    {
        showMessage("Start a new search to change");
        return;
    }
    u32 size = sSearch.settingSize;
    if (direction > 0)
        size = size == 4 ? 1 : size << 1;
    else
        size = size == 1 ? 4 : size >> 1;
    sSearch.settingSize = size;
    u32 max = cheatSearch_getMaxValue(size);
    if (sSearch.settingValue > max)
        sSearch.settingValue = max;
}

// Selects the next or the previous comparison that the next search can use.
static void changeCompare(int direction)
{
    u32 compare = sSearch.settingCompare;
    do
    {
        if (direction > 0)
            compare = compare + 1 == CHEAT_SEARCH_COMPARE_COUNT ? 0 : compare + 1;
        else
            compare = compare == 0 ? CHEAT_SEARCH_COMPARE_COUNT - 1 : compare - 1;
    } while (!cheatSearch_isCompareAllowed(&sSearch, compare));
    sSearch.settingCompare = compare;
}

static void runSearch(void)
{
    startSearchProgress();
    u32 menuStart = sResident->menuAddress;
    u32 menuEnd = menuStart + sResident->imageSectors * SECTOR_SIZE;
    bool ok = cheatSearch_run(&sSearch, (const u8*)CHEAT_SEARCH_MEMORY_START, sResident->searchMemorySize, menuStart,
        menuEnd);
    // After a search for every value, the next search compares with the previous values.
    if (!cheatSearch_isCompareAllowed(&sSearch, sSearch.settingCompare))
        sSearch.settingCompare = CHEAT_SEARCH_CHANGED;
    if (!ok || !cheatSearch_save(&sSearch))
    {
        showMessage("Error accessing the sd card");
        return;
    }
    if (sSearch.resultCount == 0)
    {
        showMessage("No results");
        return;
    }
    formatResultCount(sMessageBuffer, sSearch.resultCount);
    showMessage(sMessageBuffer);
    if (canListResults())
        sOptionCursor = OPTION_RESULTS;
}

static void openResults(void)
{
    if (!canListResults())
    {
        if (sSearch.valueSize == 0)
            showMessage("Start a search first");
        else
            showMessage(sSearch.resultCount == 0 ? "No results" : "Too many results, search again");
        return;
    }
    sSearchScreen = SEARCH_RESULTS;
    sEditing = false;
    sResultCursor = 0;
    sResultTop = 0;
}

// Handles the keys on the screen with the settings of the search.
static void handleOptionKeys(u32 keys, u32 pressed)
{
    if (sEditing)
    {
        if (handleEditKeys(keys, pressed) == EDIT_CONFIRMED)
            sSearch.settingValue = getEditedValue(getSearchSize());
        return;
    }
    if (pressed & (KEY_B | KEY_R))
    {
        closeSearch();
        return;
    }

    u32 directions = getRepeatedDirections(keys, pressed);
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
            if (cheatSearch_usesValue(sSearch.settingCompare))
                startEditing(sSearch.settingValue, getSearchSize());
            else
                showMessage("This search uses no value");
            break;
        case OPTION_SEARCH:
            runSearch();
            break;
        case OPTION_RESULTS:
            openResults();
            break;
        case OPTION_NEW:
            if (sSearch.valueSize != 0)
            {
                cheatSearch_reset(&sSearch);
                sOptionCursor = OPTION_SIZE;
                if (saveSearch())
                    showMessage("New search");
            }
            break;
        default:
            if (sSearch.lockCount != 0)
            {
                sSearch.lockCount = 0;
                sChanged = true;
                if (saveSearch())
                    showMessage("All values unlocked");
            }
            break;
    }
}

// Selects the given result, limited to the results, and scrolls the results to show it.
static void setResultCursor(int cursor)
{
    int count = sSearch.resultCount;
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

// Locks the selected result with its current value, or unlocks it. The cheats are updated when the menu is closed.
static void toggleLock(u32 address)
{
    const char* message = "Value unlocked";
    if (cheatSearch_findLock(&sSearch, address) >= 0)
    {
        cheatSearch_unlock(&sSearch, address);
    }
    else if (cheatSearch_lock(&sSearch, address, readResultValue(address), sSearch.valueSize))
    {
        message = "Value locked";
    }
    else
    {
        showMessage("Too many locked values");
        return;
    }
    sChanged = true;
    if (saveSearch())
        showMessage(message);
}

// Handles the keys on the screen with the results.
static void handleResultKeys(u32 keys, u32 pressed)
{
    u32 address = sSearch.results[sResultCursor];
    u32 size = sSearch.valueSize;
    if (sEditing)
    {
        if (handleEditKeys(keys, pressed) != EDIT_CONFIRMED)
            return;
        u32 value = getEditedValue(size);
        writeGameValue(address, value, size);
        // A locked value keeps the new value.
        if (cheatSearch_findLock(&sSearch, address) >= 0)
        {
            cheatSearch_lock(&sSearch, address, value, size);
            sChanged = true;
            if (!saveSearch())
                return;
        }
        showMessage("Value written");
        return;
    }
    if (pressed & KEY_B)
    {
        sSearchScreen = SEARCH_OPTIONS;
        return;
    }

    u32 directions = getRepeatedDirections(keys, pressed);
    int count = sSearch.resultCount;
    if (directions & KEY_LEFT)
        setResultCursor((int)sResultCursor - RESULT_VISIBLE_ROWS);
    else if (directions & KEY_RIGHT)
        setResultCursor((int)sResultCursor + RESULT_VISIBLE_ROWS);
    else if (directions & KEY_UP)
        setResultCursor(sResultCursor == 0 ? count - 1 : (int)sResultCursor - 1);
    else if (directions & KEY_DOWN)
        setResultCursor((int)sResultCursor + 1 == count ? 0 : (int)sResultCursor + 1);
    else if (pressed & KEY_A)
        startEditing(readResultValue(address), size);
    else if (pressed & KEY_START)
        toggleLock(address);
}

// Handles the keys in the description view: the directions scroll a long note.
static void handleDescriptionKeys(u32 keys, u32 pressed)
{
    if (pressed & (KEY_B | KEY_SELECT))
    {
        closeDescription();
        return;
    }
    u32 directions = getRepeatedDirections(keys, pressed);
    int page = getVisibleDescriptionRows();
    if (directions & KEY_UP)
        scrollDescription((int)sDescriptionTop - 1);
    else if (directions & KEY_DOWN)
        scrollDescription((int)sDescriptionTop + 1);
    else if (directions & KEY_LEFT)
        scrollDescription((int)sDescriptionTop - page);
    else if (directions & KEY_RIGHT)
        scrollDescription((int)sDescriptionTop + page);
}

// Handles the keys in the list. Returns false when the menu is to be closed.
static bool handleListKeys(u32 keys, u32 pressed)
{
    if (pressed & KEY_R)
    {
        openSearch();
        return true;
    }
    if (pressed & KEY_SELECT)
    {
        openDescription();
        return true;
    }
    if (pressed & KEY_B)
    {
        if (!sInFolder)
            return false;
        closeFolder();
        return true;
    }

    u32 directions = getRepeatedDirections(keys, pressed);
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
    else if (pressed & KEY_START)
        disableAll();
    return true;
}

// ---- Touch screen ----

// Selects the given entry of the list or of the results.
static void setRowCursor(int cursor)
{
    if (sSearchScreen == SEARCH_RESULTS)
        setResultCursor(cursor);
    else
        setCursor(cursor);
}

// Returns the first visible row of the open screen.
static u32 getTopRow(void)
{
    if (sSearchScreen == SEARCH_RESULTS)
        return sResultTop;
    return sDescriptionOpen ? sDescriptionTop : sListTop;
}

// Scrolls the open screen so that it starts at the given row, limited to its rows. The selected entry stays the same as
// long as it is visible.
static void scrollRows(int top)
{
    if (sDescriptionOpen)
    {
        scrollDescription(top);
        return;
    }
    bool results = sSearchScreen == SEARCH_RESULTS;
    int cursor = results ? sResultCursor : sCursor;
    int lastRow = (results ? RESULT_VISIBLE_ROWS : LIST_VISIBLE_ROWS) - 1;
    // Selecting the last and the first row that will be visible scrolls to them.
    setRowCursor(top + lastRow);
    setRowCursor(top);
    top = getTopRow();
    setRowCursor(cursor < top ? top : (cursor > top + lastRow ? top + lastRow : cursor));
}

// Moves the middle of the thumb of the scrollbar to the given height.
static void moveThumb(int y)
{
    int range = getThumbY(sDescriptionOpen ? CARD_ROWS : LIST_VISIBLE_ROWS, 1, 1) - FIRST_ROW_Y;
    int position = y - FIRST_ROW_Y - THUMB_HEIGHT / 2;
    if (position < 0)
        position = 0;
    else if (position > range)
        position = range;
    u32 last = sDescriptionOpen ? getLastDescriptionTop() : getEntryCount() - 1;
    u32 row = divide(position * last + range / 2, range);
    if (sDescriptionOpen)
        scrollDescription(row);
    else
        setCursor(row);
}

// Selects the digit of the edited number at the given position. If it is selected already, returns the button that
// changes it.
static u32 touchDigit(u32 x, u32 y)
{
    u32 left = getEditorX();
    u32 top = getEditorY();
    if (x < left || x >= left + sEditDigitCount * DIGIT_WIDTH || y + TOUCH_DIGIT_MARGIN < top ||
        y >= top + ROW_HEIGHT + TOUCH_DIGIT_MARGIN)
        return 0;
    u32 position = divide(x - left, DIGIT_WIDTH);
    if (position == sEditPosition)
        return KEY_UP;
    sEditPosition = position;
    return 0;
}

// Selects the row at the given position. Returns the button that a tap on the row presses, or 0 if there is no row.
static u32 touchRow(u32 x, u32 y)
{
    if (sDescriptionOpen || y < FIRST_ROW_Y)
        return 0;
    if (sSearchScreen == SEARCH_OPTIONS)
    {
        for (u32 option = 0; option < OPTION_COUNT; option++)
        {
            if (y - getOptionY(option) >= ROW_HEIGHT)
                continue;
            sOptionCursor = option;
            // The left half of a value that Left and Right change is the previous one.
            bool previous = option <= OPTION_COMPARE && x >= OPTION_CHOICE_LEFT - TOUCH_DIGIT_MARGIN &&
                x < (OPTION_CHOICE_LEFT + OPTION_CHOICE_RIGHT) / 2;
            return previous ? KEY_LEFT : KEY_A;
        }
        return 0;
    }
    u32 row = divide(y - FIRST_ROW_Y, ROW_HEIGHT);
    if (row >= (sSearchScreen == SEARCH_RESULTS ? CARD_ROWS : LIST_VISIBLE_ROWS))
        return 0;
    u32 entry = getTopRow() + row;
    u32 count = getEntryCount();
    u32 key = KEY_A;
    if (sSearchScreen == SEARCH_RESULTS)
    {
        entry -= RESULT_FIRST_ROW; // the row with the names of the columns becomes a large number
        count = sSearch.resultCount;
        if (x >= RESULT_LOCK_X - FOCUS_SHIFT)
            key = KEY_START;
        if (y < getRowY(RESULT_FIRST_ROW))
            return 0;
    }
    if (entry >= count)
        return 0;
    setRowCursor(entry);
    return key;
}

// The pen went down.
static void startTouch(u32 x, u32 y)
{
    sTouchTarget = TOUCH_BUTTON;
    if (sMessage && y >= CARD_BOTTOM)
    {
        // The message is in front of the buttons.
        sMessageTimer = 1;
        sTouchKeys = 0;
        return;
    }
    sTouchKeys = menuUi_getKeyAt(x, y);
    if (sTouchKeys != 0 || y >= CARD_BOTTOM)
        return;
    if (sEditing)
    {
        sTouchKeys = touchDigit(x, y);
        return;
    }
    bool scrollbar = sDescriptionOpen ? getLastDescriptionTop() != 0 : sSearchScreen == SEARCH_CLOSED && hasScrollbar();
    if (scrollbar && x >= SCROLLBAR_TOUCH_X)
    {
        sTouchTarget = TOUCH_SCROLLBAR;
        return;
    }
    sTouchTarget = TOUCH_ROW;
    sTouchKeys = touchRow(x, y);
    sTouchY = y;
    sTouchTop = getTopRow();
    sTouchFrames = 0;
}

// The pen is down on a row, or it scrolls the rows. Returns the buttons that it presses.
static u32 holdRow(int y)
{
    int distance = sTouchY - y;
    if (distance >= TOUCH_SCROLL_DISTANCE || distance <= -TOUCH_SCROLL_DISTANCE)
        sTouchTarget = TOUCH_SCROLLING;
    if (sTouchTarget == TOUCH_SCROLLING)
    {
        if (sSearchScreen != SEARCH_OPTIONS)
        {
            // The rows follow the pen.
            int rows = divide(distance < 0 ? -distance : distance, ROW_HEIGHT);
            scrollRows(sTouchTop + (distance < 0 ? -rows : rows));
        }
        return 0;
    }
    if (++sTouchFrames != TOUCH_HOLD_FRAMES || sTouchKeys == 0 || sSearchScreen != SEARCH_CLOSED)
        return 0;
    sTouchTarget = TOUCH_NOTHING;
    return KEY_SELECT;
}

// Handles the touch screen. Returns the buttons that the pen holds or presses in this frame.
static u32 handleTouch(void)
{
    const touch_input_t* touch = menuTouch_update();
    if (touch->pressed)
        startTouch(touch->x, touch->y);
    u32 keys = 0;
    if (touch->down)
    {
        if (sTouchTarget == TOUCH_BUTTON)
            keys = sTouchKeys;
        else if (sTouchTarget == TOUCH_SCROLLBAR)
            moveThumb(touch->y);
        else if (sTouchTarget != TOUCH_NOTHING)
            keys = holdRow(touch->y);
    }
    else if (touch->released)
    {
        if (sTouchTarget == TOUCH_ROW)
            keys = sTouchKeys;
        sTouchTarget = TOUCH_NOTHING;
    }
    return keys;
}

// Applies the changes and saves the persistent data. Then waits until all keys and the pen are released, so that the
// game does not react to them.
static void finishMenu(void)
{
    u32 rootCursor = sInFolder ? sRootCursor : sCursor;
    u32 rootTop = sInFolder ? sRootTop : sListTop;
    bool moved = rootCursor != sData->rootCursor || rootTop != sData->rootTop;
    sData->rootCursor = rootCursor;
    sData->rootTop = rootTop;
    if (sChanged)
    {
        sMessage = "Applying cheats...";
        sMessageTimer = 0;
        presentFrame();
        sDatabaseError = false;
        bool allFit = updateActiveCheats();
        sMessage = 0;
        if (sDatabaseError)
            showMessageAndWait("Error reading usrcheat.dat");
        else if (!allFit)
            showMessageAndWait("Too many cheats, some skipped");
    }
    if ((sChanged || moved) && !savePersistentData())
        showMessageAndWait("Error writing to the sd card");
    while (readKeys() != 0 || menuTouch_update()->down)
        presentFrame();
}

static void runMenu(void)
{
    // The sector cache is still empty, so its memory can hold the tiles of the game on their way to the file.
    waitVBlank();
    if (!menuUi_start(sResident, sSectorCache, SECTOR_CACHE_SIZE))
        return;

    menuTouch_start(sResident, (touch_hook_t*)((u8*)&cheatmenu_header + cheatmenu_header.touchHookOffset));
    sCursor = sData->rootCursor;
    sListTop = sData->rootTop;
    setCursor(sCursor);
    resetSelectionAnimation();

    u32 previousKeys = readKeys();
    while (true)
    {
        if (!sDescriptionOpen && sSearchScreen == SEARCH_CLOSED)
        {
            updateRows();
            updateSelectedName();
        }
        if (sDatabaseError)
        {
            showMessage("Error reading usrcheat.dat");
            sDatabaseError = false;
        }
        presentFrame();

        u32 keys = readKeys() | handleTouch();
        u32 pressed = keys & ~previousKeys;
        previousKeys = keys;
        if (sDescriptionOpen)
        {
            handleDescriptionKeys(keys, pressed);
        }
        else if (sSearchScreen == SEARCH_OPTIONS)
        {
            handleOptionKeys(keys, pressed);
        }
        else if (sSearchScreen == SEARCH_RESULTS)
        {
            handleResultKeys(keys, pressed);
        }
        else if (!handleListKeys(keys, pressed))
        {
            break;
        }
    }

    finishMenu();
    // After the vblank, the arm7 does not run the touch hook anymore, so the resident part may replace the menu image.
    menuTouch_stop();
    waitVBlank();
    menuUi_stop(sResident, sSectorCache, SECTOR_CACHE_SIZE);
}

u32 cheatmenu_main(cheat_menu_resident_t* resident, u32 numberOfCheats)
{
    sResident = resident;
    sData = (cheat_menu_data_t*)((u8*)&cheatmenu_header + cheatmenu_header.dataOffset);
    sNumberOfCheats = numberOfCheats;
    runMenu();
    return sNumberOfCheats;
}
