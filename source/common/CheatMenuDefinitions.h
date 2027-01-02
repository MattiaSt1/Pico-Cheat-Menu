#pragma once

// Interface between the parasite, the installer, the resident part and the in-game cheat menu.
//
// The cheat list that the parasite passes to the real Pico Loader contains the enabled cheats and the resident part
// of the cheat menu. Pico Loader places the list in the ARM7 memory of the game, and its ARM7 cheat engine runs the
// cheats every frame. The resident part stays in the list while the game runs: when the button combination is
// pressed, it loads the menu image from the cheat menu file into memory that holds the game's code, runs the menu and
// then restores the game's code.
//
// Layout of the cheat list:
//   - cheat_menu_list_header_t, which ends with the marker cheat;
//   - the enabled cheats (pload_cheat_t), followed by the room for cheats that are turned on later;
//   - the resident part (cheat_menu_resident_t followed by its code), at the offset in marker[5];
//   - a copy of the launcher's DLDI driver, at cheat_menu_resident_t::dldiOffset from the start of the resident part;
//   - the DNS hook, if the console has a Wi-Fi connection (see DnsHookDefinitions.h).
//
// Layout of the cheat menu file (CHEAT_MENU_FILE_PATH):
//   - the menu image: the menu code (starting with cheat_menu_image_header_t) and, from the next sector boundary,
//     the cheat menu data of the game (cheat_menu_data_t);
//   - the same number of sectors again, where the resident part saves the game's code while the menu is open;
//   - CHEAT_MENU_VRAM_SECTORS sectors, where the menu saves the tiles of the game that it replaces.
//
// Layout of the cheat search file (CHEAT_SEARCH_FILE_PATH), see menu/cheatSearch.h:
//   - the state of the search (cheat_search_state_t), which the parasite clears on every start;
//   - the state before the last search, to undo it;
//   - two areas, or only one if the SD card is almost full. Each has one sector of result bits for every group of
//     CHEAT_SEARCH_GROUP_SIZE bytes of the scanned memory, and the snapshot of the scanned memory at a search. The
//     searches use the areas in turn, so that the one before the last search is still there.

/// @brief The folder on the SD card with all files that the parasite creates.
#define PARASITE_FOLDER_PATH            "/_pico/parasite"

/// @brief Path of the cheat menu file on the SD card.
#define CHEAT_MENU_FILE_PATH            PARASITE_FOLDER_PATH "/cheatmenu.bin"

/// @brief Maximum number of sector runs that describe the location of the game's block in usrcheat.dat.
#define CHEAT_MENU_MAX_SECTOR_RUNS      32

/// @brief Whether the cheats of the game in usrcheat.dat could be read.
#define CHEAT_DATABASE_OK               0 // also if the file or the game in it is missing
#define CHEAT_DATABASE_DAMAGED          1 // some cheats are missing or do not work
#define CHEAT_DATABASE_UNREADABLE       2 // no cheats
#define CHEAT_DATABASE_FRAGMENTED       3 // no cheats, the file is in too many pieces on the SD card

/// @brief Maximum number of sector runs of the cheat menu file.
#define CHEAT_MENU_MAX_FILE_RUNS        8

/// @brief Size of an SD card sector in bytes.
#define CHEAT_MENU_SECTOR_SIZE          512

/// @brief Number of sectors at the end of the cheat menu file for the tiles of the game: the 16 KB of VRAM bank I.
#define CHEAT_MENU_VRAM_SECTORS         32

/// @brief Magic values in the marker cheat, used by the installer to find the cheat list in the ARM7 memory.
#define CHEAT_MENU_LIST_MAGIC0          0x50434D30
#define CHEAT_MENU_LIST_MAGIC1          0x4E554D45

/// @brief Opcode of each instruction of the marker cheat. D2 (next and flush) has no effect outside of a loop, so the
///        marker cheat does nothing when the cheat engine runs it, except for the calls of the hooks.
#define CHEAT_MENU_MARKER_OPCODE        0xD2000000

/// @brief The byte of the user settings with the language of the console (bits 0-2), in the memory that Pico Loader
///        prepares for the game. In DS mode, the main memory is mirrored there.
#define CHEAT_MENU_LANGUAGE_ADDRESS     0x02FFFCE4
#define CHEAT_MENU_LANGUAGE_MASK        7

/// @brief Opcode that writes a byte to CHEAT_MENU_LANGUAGE_ADDRESS. It does so in every frame, since the ARM7 of the
///        game reads the user settings from the firmware again when it starts.
#define CHEAT_MENU_LANGUAGE_OPCODE      (0x20000000 | CHEAT_MENU_LANGUAGE_ADDRESS)

/// @brief Opcode that runs the ARM7 code after it, in ARM state.
#define CHEAT_MENU_RUN_CODE_OPCODE      0xC2000000

/// @brief The ARM7 instructions in cheat_menu_list_header_t::arm7Call while it does nothing and while it runs code of
///        the menu: bx lr, and ldr pc, [pc, #-4], which jumps to the address after it.
#define CHEAT_MENU_ARM7_CALL_RETURN     0xE12FFF1E
#define CHEAT_MENU_ARM7_CALL_JUMP       0xE51FF004

/// @brief Path of the cheat search file on the SD card. The parasite creates it once and clears the search of the
///        previous game on every start; the menu stores the state of the cheat search in it.
#define CHEAT_SEARCH_FILE_PATH          PARASITE_FOLDER_PATH "/cheatsearch.bin"

/// @brief The memory that the cheat search scans, as the game sees it: at most the 4 MB of main memory in DS mode, and
///        in DSi mode the main memory up to the cheat list and the ARM7 code (see the arena in installer.cpp), since
///        DSi-enhanced games keep their data far above the first 4 MB. The installer stores the size in the resident
///        part, see cheatSearch_getMemorySize.
#define CHEAT_SEARCH_MEMORY_START       0x02000000
#define CHEAT_SEARCH_MEMORY_SIZE_DS     0x00400000
#define CHEAT_SEARCH_MEMORY_SIZE_DSI    0x00F80000

/// @brief The memory is scanned in groups of this many bytes. Each group has one sector of result bits (one bit per
///        byte) and its own sectors in the snapshot of the values.
#define CHEAT_SEARCH_GROUP_SIZE         4096
#define CHEAT_SEARCH_GROUP_COUNT        (CHEAT_SEARCH_MEMORY_SIZE_DSI / CHEAT_SEARCH_GROUP_SIZE)

/// @brief A search goes through the memory in blocks of 4 groups, so the size of the scanned memory is a multiple of
///        this size.
#define CHEAT_SEARCH_BLOCK_SIZE         (4 * CHEAT_SEARCH_GROUP_SIZE)

/// @brief Layout of the cheat search file, in sectors: the state of the search, the state to undo the last search and
///        the areas.
#define CHEAT_SEARCH_STATE_SECTORS      3
#define CHEAT_SEARCH_UNDO_SECTOR        CHEAT_SEARCH_STATE_SECTORS
#define CHEAT_SEARCH_AREAS_SECTOR       (CHEAT_SEARCH_UNDO_SECTOR + CHEAT_SEARCH_STATE_SECTORS)

/// @brief The sectors that an area has for each group: its result bits and its snapshot.
#define CHEAT_SEARCH_GROUP_SECTORS      (1 + CHEAT_SEARCH_GROUP_SIZE / CHEAT_MENU_SECTOR_SIZE)

/// @brief The size of the cheat search file with one area, or with two, which undoing a search needs.
#define CHEAT_SEARCH_FILE_SECTORS(areas)    (CHEAT_SEARCH_AREAS_SECTOR + \
                                             (areas) * CHEAT_SEARCH_GROUP_COUNT * CHEAT_SEARCH_GROUP_SECTORS)

/// @brief Maximum number of values that the cheat search keeps locked, each with a cheat in the cheat list.
#define CHEAT_SEARCH_MAX_LOCKS          16

/// @brief Maximum number of cheats that the user can save for a game (see MyCheatDefinitions.h).
#define MY_CHEATS_MAX                   15

/// @brief Size of a cheat that writes a single value, for a locked value or a cheat of the user: the length and three
///        opcodes (offset, write, end).
#define VALUE_CHEAT_SIZE                (4 + 3 * 8)

/// @brief A run of consecutive SD card sectors.
typedef struct
{
    u32 sector;
    u32 count;
} cheat_menu_sector_run_t;

/// @brief Where a file is on the SD card.
typedef struct
{
    /// @brief Number of sectors of the file, or 0 if it cannot be used.
    u32 sectorCount;

    /// @brief Number of valid entries in \see runs.
    u32 runCount;

    cheat_menu_sector_run_t runs[CHEAT_MENU_MAX_FILE_RUNS];
} cheat_menu_file_t;

/// @brief Start of the cheat list passed to the real Pico Loader, compatible with pload_cheats_t. The first cheat is
///        the marker, which only runs the hooks; the enabled cheats follow it.
typedef struct
{
    /// @brief pload_cheats_t::length: the size of the whole list, including the resident part, the DLDI driver and the
    ///        hooks.
    u32 length;

    /// @brief pload_cheats_t::numberOfCheats: the marker cheat and the enabled cheats.
    u32 numberOfCheats;

    /// @brief pload_cheat_t::length of the marker cheat, always CHEAT_MENU_MARKER_LENGTH.
    u32 markerLength;

    /// @brief The marker cheat: D2000000 MAGIC0, D2000000 MAGIC1, D2000000 residentOffset, D2000000 residentSize.
    ///        residentOffset is relative to the start of the list, residentSize includes everything after it.
    u32 marker[8];

    /// @brief The next part of the marker cheat keeps the language of the settings in the user settings of the game
    ///        (\see CHEAT_MENU_LANGUAGE_OPCODE), or is D2000000 0 if the game uses the language of the console.
    u32 language[2];

    /// @brief The next part of the marker cheat lets the menu run code on the ARM7, to read the time (see
    ///        menu/menuArm7.h) and to stop it for a soft reset (see menu/softReset.c): C2000000 8 with two words of
    ///        ARM7 code. The code is a return, until the menu replaces it with a jump to the address in the second
    ///        word.
    u32 arm7Call[4];

    /// @brief The end of the marker cheat runs the DNS hook or the Wi-Fi bridge: C2000000 8 with a jump, which has one
    ///        or two words. It is D2000000 0 twice if the game uses neither of them.
    u32 wifiCall[4];
} cheat_menu_list_header_t;

/// @brief Takes the place of the magic value in marker[3] in the stub (\see cheat_menu_list_stub_t).
#define CHEAT_MENU_STUB_MAGIC1          0x42555453

/// @brief A cheat list without cheats, compatible with pload_cheats_t. In DSi mode the ARM7 memory of a game is small,
///        and the Wi-Fi of the game needs it. The parasite therefore passes this stub to the real Pico Loader, and the
///        installer places the cheat list at the end of the main memory of the game, which it makes a bit smaller. When
///        the cheat engine runs the stub for the first time, its code makes the engine use the cheat list instead.
typedef struct
{
    u32 length;
    u32 numberOfCheats; // 1
    u32 cheatLength;    // of marker to list

    /// @brief D2000000 MAGIC0, D2000000 STUB_MAGIC1.
    u32 marker[4];

    /// @brief C2000000 with the size of the code, the code and the address of the cheat list, which is 0 until the
    ///        installer has placed it.
    u32 runCode[2];
    u32 code[13];
    u32 list;
    u32 padding[9]; // Pico Loader places its own buffer after it
} cheat_menu_list_stub_t;

/// @brief The code of the stub. It replaces its own address in the literals of the cheat engine, after the return
///        address:
///          ldr r2, list; cmp r2, #0; bxeq lr; adr r1, stub; bic r0, lr, #3; mov r3, #256
///          1: ldr r12, [r0], #4; cmp r12, r1; streq r2, [r0, #-4]; bxeq lr; subs r3, r3, #1; bne 1b; bx lr
#define CHEAT_MENU_STUB_CODE \
{ \
    0xE59F202C, 0xE3520000, 0x012FFF1E, 0xE24F1038, 0xE3CE0003, 0xE3A03C01, \
    0xE490C004, 0xE15C0001, 0x05002004, 0x012FFF1E, 0xE2533001, 0x1AFFFFF9, 0xE12FFF1E \
}

/// @brief The length of the marker cheat.
#define CHEAT_MENU_MARKER_LENGTH        (sizeof(((cheat_menu_list_header_t*)0)->marker) + \
                                         sizeof(((cheat_menu_list_header_t*)0)->language) + \
                                         sizeof(((cheat_menu_list_header_t*)0)->arm7Call) + \
                                         sizeof(((cheat_menu_list_header_t*)0)->wifiCall))

/// @brief Header at the start of the resident part. The resident part is position independent.
typedef struct
{
    /// @brief Offset of the OS_IrqHandler hook from the start of the resident part (read-only).
    u32 irqHookOffset;

    /// @brief Size of the resident part in memory, including its zero-initialized data (read-only).
    u32 totalSize;

    /// @brief Offset of the copy of the DLDI driver from the start of the resident part (set by the parasite).
    u32 dldiOffset;

    /// @brief Number of sectors of the menu image. The cheat menu file has the same number of sectors after the image
    ///        to save the game's code, followed by the sectors for the tiles (set by the parasite). It is 0 if there is
    ///        no menu: the cheat list then only applies the settings, and the code of the resident part never runs.
    u32 imageSectors;

    /// @brief The sectors of the cheat menu file (set by the parasite).
    u32 fileRunCount;
    cheat_menu_sector_run_t fileRuns[CHEAT_MENU_MAX_FILE_RUNS];

    /// @brief Address in OS_IrqHandler where execution continues after the hook (set by the installer).
    u32 irqHandlerContinueAddress;

    /// @brief Address of the SDK lock that protects the DS card slot, an OSLockWord (set by the installer).
    u32 cardLockAddress;

    /// @brief The DLDI driver (dldi_header_t), relocated for its address in the resident part (set by the installer).
    const void* dldiDriver;

    /// @brief The cheat list, at the address the game uses (set by the installer).
    cheat_menu_list_header_t* list;

    /// @brief Address of the game's code that the menu image replaces while the menu is open, imageSectors sectors
    ///        long (set by the installer).
    u32 menuAddress;

    /// @brief KEYINPUT bits of the combination that opens the menu (set by the parasite).
    u32 hotkey;

    /// @brief Size of the memory that the cheat search scans (set by the installer).
    u32 searchMemorySize;

    /// @brief 1 if the console runs the game in DSi mode, or 0 in DS mode (set by the installer, right before the game
    ///        starts). The game may have turned off the registers that indicate the mode by the time the menu runs.
    u32 dsiMode;

    /// @brief 1 if a DSi runs the game in DS mode with the ARM9 at 134 MHz instead of 67 MHz (set by the installer).
    u32 cpuBoost;

    /// @brief Number of cheats of locked values at the start of the enabled cheats (set by the menu). They end with the
    ///        cheat search of the game, so the parasite does not keep them after a soft reset. The cheats of the user
    ///        follow them (\see myCheatCount).
    u32 lockCheatCount;

    /// @brief The first cluster and the size of the ROM, with which the parasite finds it after a soft reset (set by
    ///        the parasite).
    u32 romStartCluster;
    u32 romSize;

    /// @brief Address of code of the game that only runs when the game starts. The resident part replaces it with the
    ///        second part of the fast hook, or keeps the slow hook of the installer if it is 0 (set by the installer).
    u32 fastHookAddress;

    /// @brief Number of instructions of OS_IrqHandler that a hook replaces, 9 or 13 (set by the installer).
    u32 irqHandlerWords;

    /// @brief 1 if the ARM9 of the console can run at 134 MHz, which the parasite cannot detect after a soft reset in
    ///        DS mode (set by the parasite).
    u32 supportsCpuBoost;

    /// @brief 1 if the console supports the DSi features of the game (set by the parasite).
    u32 dsiGame;

    /// @brief Number of cheats of the user after those of the locked values (set by the parasite and the menu). After a
    ///        soft reset, the parasite takes them from their file (see MyCheatDefinitions.h).
    u32 myCheatCount;

    /// @brief The settings that apply to the game, for the screen of the menu that shows them (\see
    ///        gameSettings_pack), and the address of \see DNS_SERVER_CUSTOM (set by the parasite).
    u32 settings;
    u32 customDns;
} cheat_menu_resident_t;

/// @brief Header at the start of the menu image. The menu code is position independent.
typedef struct
{
    /// @brief Offset of the entry point from the start of the image (read-only). The resident part calls it as
    ///        u32 entry(cheat_menu_resident_t* resident, u32 numberOfCheats), which returns the new number of cheats
    ///        of the cheat list.
    u32 entryOffset;

    /// @brief Size of the menu code in memory, including its zero-initialized data (read-only).
    u32 totalSize;

    /// @brief Offset of the cheat menu data from the start of the image, a multiple of the sector size (set by the
    ///        parasite).
    u32 dataOffset;
} cheat_menu_image_header_t;

/// @brief The cheat menu data of the game, at the end of the menu image. Written by the parasite; all offsets are
///        relative to the start of this struct.
typedef struct
{
    /// @brief Size of the persistent part at the start of the data (this struct and the enable bits), which the menu
    ///        writes back to the cheat menu file when it is closed.
    u32 persistentSize;

    /// @brief The position in the root list when the menu was last closed.
    u32 rootCursor;
    u32 rootTop;

    /// @brief Size of all enabled cheats in the cheat list, including the ones that do not fit in it. The cheats of
    ///        locked values are not included.
    u32 enabledCheatsSize;

    /// @brief Offset of the enable bits: one bit per item of the database, followed by one bit per extra cheat.
    u32 enabledBitsOffset;

    /// @brief Whether the cheats of the game could be read (\see CHEAT_DATABASE_OK).
    u32 databaseStatus;

    /// @brief Size of the game's block in usrcheat.dat in bytes, or 0 if the game is not in the database.
    u32 blockSize;

    /// @brief Offset of the start of the block in the first sector of the first sector run.
    u32 blockSectorOffset;

    /// @brief Number of valid entries in \see sectorRuns.
    u32 sectorRunCount;

    /// @brief The SD card sectors that contain the block.
    cheat_menu_sector_run_t sectorRuns[CHEAT_MENU_MAX_SECTOR_RUNS];

    /// @brief Number of database items (folders and cheats), in database order.
    u32 itemCount;

    /// @brief 2 if the item offsets are u16 entries holding the offset divided by 4, or 0 if they are u32 entries
    ///        holding the offset.
    u32 itemOffsetShift;

    /// @brief Offset of the table with the offset of every item in the block.
    u32 itemOffsetsOffset;

    /// @brief Indices (u16) of the items at the root level of the database: folders and cheats outside of folders.
    u32 rootCount;
    u32 rootItemsOffset;

    /// @brief Launcher cheats that are not in the database (pload_cheat_t, already preprocessed, stored one after the
    ///        other). The menu shows them after the root items.
    u32 extraCheatCount;
    u32 extraCheatsOffset;

    /// @brief The sectors of the cheat search file (CHEAT_SEARCH_FILE_PATH), or no runs if the parasite could not
    ///        create it. The menu then has no cheat search.
    u32 searchRunCount;
    cheat_menu_sector_run_t searchRuns[CHEAT_MENU_MAX_FILE_RUNS];

    /// @brief The SD card sector for the cheats of the user (\see my_cheats_t), or 0 if they cannot be saved, and the
    ///        game that is stored in it.
    u32 myCheatsSector;
    u32 gameCode;
    u32 headerCrc;

    /// @brief picoLoader9.bin and picoLoader7.bin of the parasite, which start the game again or return to Pico
    ///        Launcher (see menu/softReset.h).
    cheat_menu_file_t loader9;
    cheat_menu_file_t loader7;

    /// @brief 1 if Pico Loader can start the game again. It cannot do that with DSiWare.
    u32 gameRestarts;

    /// @brief 1 if the boot file of the DSpico (usually Pico Launcher) is on the SD card.
    u32 launcherExists;
} cheat_menu_data_t;

/// @brief Returns the size of the memory that the cheat search scans. In DS mode the cheat list is inside the main
///        memory: the search stops before it, so that the cheat list, the resident part and the DLDI driver are never
///        results that can be changed or locked.
/// @param listAddress The address of the cheat list, as the game sees it.
/// @param maxSize The size for the mode of the game, CHEAT_SEARCH_MEMORY_SIZE_DS or CHEAT_SEARCH_MEMORY_SIZE_DSI.
/// @return The size in bytes, a multiple of CHEAT_SEARCH_BLOCK_SIZE.
static inline u32 cheatSearch_getMemorySize(u32 listAddress, u32 maxSize)
{
    u32 listOffset = (listAddress - CHEAT_SEARCH_MEMORY_START) & ~(CHEAT_SEARCH_BLOCK_SIZE - 1);
    return listOffset < maxSize ? listOffset : maxSize;
}

/// @brief Returns the number of cheats of locked values and of the user at the start of the enabled cheats of a cheat
///        list. The counts are in memory that the game could have overwritten, so they are ignored if they do not fit
///        the list.
/// @param list The cheat list. marker[5] must be the offset of a resident part inside the list.
/// @return The number of cheats, each with VALUE_CHEAT_SIZE bytes, or 0 if the counts are not valid.
static inline u32 cheatMenuList_getValueCheatCount(const cheat_menu_list_header_t* list)
{
    const cheat_menu_resident_t* resident = (const cheat_menu_resident_t*)((const u8*)list + list->marker[5]);
    if (resident->lockCheatCount > CHEAT_SEARCH_MAX_LOCKS || resident->myCheatCount > MY_CHEATS_MAX)
        return 0;
    u32 count = resident->lockCheatCount + resident->myCheatCount;
    u32 room = list->marker[5] - sizeof(*list);
    return count < list->numberOfCheats && count * VALUE_CHEAT_SIZE <= room ? count : 0;
}

/// @brief Writes a cheat that writes a value in every frame, in the format of the cheat list (pload_cheat_t). The cheat
///        engine of Pico Loader runs Action Replay codes: D3 sets the offset to 0, a code of type 0, 1 or 2 writes 32,
///        16 or 8 bits, and D2 ends the cheat.
/// @param words The destination, VALUE_CHEAT_SIZE bytes.
/// @param size The size of the value in bytes: 1, 2 or 4.
static inline void valueCheat_write(u32* words, u32 address, u32 value, u32 size)
{
    u32 type = size == 1 ? 0x20000000 : (size == 2 ? 0x10000000 : 0);
    words[0] = VALUE_CHEAT_SIZE - 4; // pload_cheat_t::length
    words[1] = 0xD3000000;
    words[2] = 0;
    words[3] = type | (address & 0x0FFFFFFF);
    words[4] = value;
    words[5] = 0xD2000000;
    words[6] = 0;
}
