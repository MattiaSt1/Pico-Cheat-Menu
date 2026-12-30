#pragma once

// The cheats of the game: their names, notes and opcodes in usrcheat.dat, and which of them are on.
//
// The database stays on the SD card. The game's block in it is read through its sector runs with the DLDI driver of the
// resident part, and a few sectors are cached. The offsets are relative to the start of the block. A read error is
// remembered until cheatData_takeError is called.

#include "menuState.h"

#define ITEM_FLAG_FOLDER        (1u << 28)
#define ITEM_SIZE_MASK          0x00FFFFFF
// The top byte of the flags of a folder in which at most one cheat can be on.
#define ITEM_ONE_ONLY_FOLDER    0x11

// Returned by cheatData_readOpcodes when the opcodes do not fit in the given room.
#define OPCODES_DO_NOT_FIT      0xFFFFFFFF

/// @brief Returns whether the database could not be read since the last call of cheatData_takeError.
bool cheatData_hasError(void);

/// @brief Returns the same as cheatData_hasError and forgets the error.
bool cheatData_takeError(void);

/// @brief Remembers an error in the database that the caller found.
void cheatData_setError(void);

/// @brief Empties the sector cache and returns its memory, aligned to 32 bytes. Stores its size in sectors in *sectors.
///        The memory can be used for other transfers until the database is read again.
void* cheatData_getCacheMemory(u32* sectors);

/// @brief Advances *offset past the zero-terminated string at *offset, which must end before end. Returns false and
///        remembers the error if the string cannot be read.
bool cheatData_skipString(u32* offset, u32 end);

/// @brief Decodes the UTF-8 character at *offset, which must be before end, and advances *offset past it. Returns the
///        code point; '?' for an invalid sequence, which never includes the byte that ends it, so a terminator is never
///        skipped; or 0 at the terminator, at end and on a read error.
u32 cheatData_readUtf8(u32* offset, u32 end);

/// @brief Returns the character that shows the given code point: the font has the ASCII characters, Latin-1 letters
///        lose their accents and other characters become '?'.
char cheatData_toDisplayChar(u32 codePoint);

/// @brief Returns the offset of the given item in the game's block.
u32 cheatData_getItemOffset(u32 item);

/// @brief Returns the offset of the end of the given item: the start of the next item, or the end of the block.
u32 cheatData_getItemEnd(u32 item);

/// @brief Returns the flags of the given item, or 0 if they cannot be read.
u32 cheatData_getItemFlags(u32 item);

/// @brief Returns the number of cheats in the given folder, from its flags. If the database is damaged, the last folder
///        can have fewer cheats than its flags state.
u32 cheatData_getFolderSize(u32 folderItem, u32 flags);

/// @brief Reads the name of the given item for display, at most maxLength characters. Returns its length.
u32 cheatData_readItemName(u32 item, char* dst, u32 maxLength);

/// @brief Reads the opcodes of the given cheat item into dst, which has room for maxWords words. Returns the number of
///        opcode words, OPCODES_DO_NOT_FIT if they do not fit, or 0 if the cheat has no opcodes or cannot be read
///        (which is remembered as an error).
u32 cheatData_readOpcodes(u32 item, u32* dst, u32 maxWords);

/// @brief Returns the index that stands for the folder with the cheats of the user (see myCheats.h). It follows the
///        indices of all other cheats, and those of the cheats of the user follow it.
u32 cheatData_getMyFolder(void);

/// @brief Returns whether the given cheat is on. The index of a cheat is its item in the database, the number of items
///        plus the index of an extra cheat, or cheatData_getMyFolder() + 1 plus the index of a cheat of the user.
bool cheatData_isEnabled(u32 index);

/// @brief Turns the given cheat on or off. The size of all enabled cheats follows.
void cheatData_setEnabled(u32 index, bool enabled);

/// @brief Turns off all cheats of the game, also those of the user.
void cheatData_disableAll(void);

/// @brief Writes the persistent part of the cheat menu data (the enable bits and the position in the list) back to the
///        menu image in the cheat menu file, for the next time the menu is opened. The data starts at a sector boundary
///        of the image.
bool cheatData_save(void);
