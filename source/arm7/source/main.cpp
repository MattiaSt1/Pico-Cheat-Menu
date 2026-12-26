// Arm7 part of the Pico Cheat Parasite.
//
// The launcher boots the parasite as if it were Pico Loader. The arm7 part copies what the launcher passed (the load
// parameters, the DLDI driver and the cheats) to the mailbox, mounts the sd card with the DLDI driver and loads the
// real Pico Loader from /_pico/loader/. Then it prepares the in-game cheat menu of the game:
//   1. It checks that the arm9 binary of the game contains the SDK function that the menu hooks (OS_IrqHandler).
//   2. It indexes the cheats of the game in usrcheat.dat (CheatDatabase).
//   3. It writes the menu image (the menu code and the cheat menu data) to the cheat menu file, and prepares the cheat
//      search file. The menu is installed even if the game has no cheats, so that the cheat search can be used.
//   4. It builds the cheat list for the real Pico Loader: the marker, the launcher cheats, room for more cheats, the
//      resident part of the menu with a copy of the DLDI driver, and the DNS hook.
// Meanwhile the arm9 part shows the progress on the status screen. It then decides whether the real Pico Loader can
// run the menu and boots it (see arm9/source/main.cpp).

#include "common.h"
#include <string.h>
#include "globalHeap.h"
#include "loader/DldiDriver.h"
#include "loader/CheatDatabase.h"
#include "loader/CheatPreprocessor.h"
#include "loader/DsMode.h"
#include "loader/ParasiteSettings.h"
#include "loader/TouchScreen.h"
#include "loader/WifiSettings.h"
#include "ParasiteDefinitions.h"
#include "GameScanner.h"
#include "ndsHeader.h"
#include "wifiCrc.h"
#include "cheatMenu_bin.h"
#include "resident_bin.h"

/// @brief Address in arm7 WRAM of the stub that hands over to the real Pico Loader (handoff.s).
#define HANDOFF_STUB_ADDRESS    0x0380F000

#define REG_VCOUNT              (*(vu16*)0x04000006)
#define FIRST_VBLANK_LINE       192

/// @brief Maximum sizes of the binaries of the real Pico Loader.
#define REAL_LOADER7_MAX_SIZE   0x40000
#define REAL_LOADER9_MAX_SIZE   0x20000

/// @brief Free space that the cheat search file leaves on the sd card besides the room for the cheat menu file, so that
///        the real Pico Loader can still create the save file of the game.
#define SEARCH_FILE_FREE_SPACE  0x100000

FATFS gFatFs;
DldiDriver* gDiskDriver;

extern "C" void __libc_init_array();
extern "C" u8 arm7HandoffStart[], arm7HandoffEnd[];

/// @brief The next free address after the mailbox, for \see reserve.
static u32 sNextFree = PARASITE_MAILBOX_ADDRESS + sizeof(parasite_mailbox_t);

static u32 align32(u32 value)
{
    return (value + 31) & ~31u;
}

static u32 alignToSector(u32 value)
{
    return (value + CHEAT_MENU_SECTOR_SIZE - 1) & ~(CHEAT_MENU_SECTOR_SIZE - 1);
}

/// @brief Allocates memory after the mailbox, 32-byte aligned, for data that the arm9 part or the real Pico Loader
///        uses. This memory is never freed. Returns \c nullptr if there is not enough room.
static void* reserve(u32 size)
{
    u32 address = align32(sNextFree);
    if (size > PARASITE_MAILBOX_ADDRESS + PARASITE_MAILBOX_SIZE - address)
        return nullptr;
    sNextFree = address + size;
    return (void*)address;
}

/// @brief Reports a fatal error to the arm9 part, which shows it on the status screen, and stops.
[[noreturn]] static void fail(u32 error)
{
    ((parasite_mailbox_t*)PARASITE_MAILBOX_ADDRESS)->error = error;
    while (true);
}

static bool readAt(FIL* file, u32 offset, void* buffer, u32 size)
{
    UINT bytesRead;
    return f_lseek(file, offset) == FR_OK && f_read(file, buffer, size, &bytesRead) == FR_OK && bytesRead == size;
}

/// @brief Deletes the files that older versions of the parasite created. All other files in the folder of Pico Loader
///        stay.
static void deleteOldFiles()
{
    static const char* const sPaths[] = { PARASITE_OLD_FILE_PATHS };
    for (auto path : sPaths)
        f_unlink(path);
}

/// @brief Loads the combination that opens the menu from \see PARASITE_HOTKEY_PATH. A missing, truncated or invalid
///        file gives the default combination.
static u32 loadHotkey()
{
    FIL file;
    if (f_open(&file, PARASITE_HOTKEY_PATH, FA_READ) != FR_OK)
        return CHEAT_MENU_DEFAULT_HOTKEY;
    u32 hotkey;
    bool valid = f_size(&file) == sizeof(hotkey) && readAt(&file, 0, &hotkey, sizeof(hotkey)) &&
        cheatMenuHotkey_isValid(hotkey);
    f_close(&file);
    return valid ? hotkey : CHEAT_MENU_DEFAULT_HOTKEY;
}

/// @brief Saves the combination requested by the hotkey editor of the arm9 part and, on success, makes it the
///        combination of the resident part. The result is reported in parasite_mailbox_t::hotkeyStatus.
static void saveHotkey(parasite_mailbox_t* box)
{
    u32 hotkey = box->requestedHotkey;
    bool saved = false;
    if (box->installCheatMenu && cheatMenuHotkey_isValid(hotkey))
    {
        // The file is overwritten in place and only then cut to size, so that a failed write leaves the previous
        // combination in the file instead of an empty file.
        FIL file;
        if (f_open(&file, PARASITE_HOTKEY_PATH, FA_OPEN_ALWAYS | FA_WRITE) == FR_OK)
        {
            UINT written;
            saved = f_write(&file, &hotkey, sizeof(hotkey), &written) == FR_OK && written == sizeof(hotkey) &&
                f_truncate(&file) == FR_OK && f_sync(&file) == FR_OK;
            if (f_close(&file) != FR_OK)
                saved = false;
        }
    }
    if (saved)
    {
        auto resident = (cheat_menu_resident_t*)((u8*)box->cheatList + box->cheatList->marker[5]);
        resident->hotkey = hotkey;
        box->hotkey = hotkey;
    }
    box->hotkeyStatus = saved ? PARASITE_HOTKEY_SAVED : PARASITE_HOTKEY_FAILED;
}

/// @brief Returns the entry of the given game in \see PARASITE_DS_MODE_PATH.
static parasite_mode_entry_t getModeEntry(const nds_header_ntr_t* romHeader)
{
    return { romHeader->gameCode, romHeader->headerCrc };
}

/// @brief Returns whether the given game was set to start in DS mode.
static bool loadStartInDsMode(const parasite_mode_entry_t& game)
{
    FIL file;
    if (f_open(&file, PARASITE_DS_MODE_PATH, FA_READ) != FR_OK)
        return false;
    bool found = false;
    parasite_mode_entry_t entry;
    for (u32 offset = 0; !found && readAt(&file, offset, &entry, sizeof(entry)); offset += sizeof(entry))
        found = entry.gameCode == game.gameCode && entry.headerCrc == game.headerCrc;
    f_close(&file);
    return found;
}

/// @brief Saves whether the given game starts in DS mode. Only the entry of the game is written, so that a failed write
///        does not change the other games. If saving fails, the choice still applies to this start.
static void saveStartInDsMode(const parasite_mode_entry_t& game, bool startInDsMode)
{
    FIL file;
    if (f_open(&file, PARASITE_DS_MODE_PATH, FA_OPEN_ALWAYS | FA_READ | FA_WRITE) != FR_OK)
        return;
    // The entry of the game, or else the first free entry, or else a new one at the end.
    parasite_mode_entry_t entry;
    u32 freeOffset = ~0u;
    u32 offset = 0;
    bool found = false;
    while (readAt(&file, offset, &entry, sizeof(entry)))
    {
        found = entry.gameCode == game.gameCode && entry.headerCrc == game.headerCrc;
        if (found)
            break;
        if (freeOffset == ~0u && entry.gameCode == 0 && entry.headerCrc == 0)
            freeOffset = offset;
        offset += sizeof(entry);
    }
    if (found != startInDsMode)
    {
        entry = startInDsMode ? game : parasite_mode_entry_t { 0, 0 };
        if (startInDsMode && freeOffset != ~0u)
            offset = freeOffset;
        UINT written;
        if (f_lseek(&file, offset) == FR_OK)
            f_write(&file, &entry, sizeof(entry), &written);
    }
    f_close(&file);
}

/// @brief Loads the given file into reserved memory. Returns \c nullptr if it is missing, empty, larger than
///        \p maximumSize or cannot be read.
static void* loadFile(const char* path, u32 maximumSize, u32& size)
{
    FIL file;
    if (f_open(&file, path, FA_READ) != FR_OK)
        return nullptr;
    size = f_size(&file);
    void* data = size != 0 && size <= maximumSize ? reserve((size + 3) & ~3) : nullptr;
    if (data && !readAt(&file, 0, data, size))
        data = nullptr;
    f_close(&file);
    return data;
}

/// @brief Returns whether the given rom path names the boot file of the DSpico (\see PARASITE_BOOT_FILE_NAME).
static bool isBootFile(const char* romPath, u32 maximumLength)
{
    u32 length = strnlen(romPath, maximumLength);
    if (length == maximumLength)
        return false;
    u32 nameStart = length;
    while (nameStart != 0 && romPath[nameStart - 1] != '/' && romPath[nameStart - 1] != ':')
        nameStart--;
    const char* name = romPath + nameStart;
    const char* bootFileName = PARASITE_BOOT_FILE_NAME;
    u32 i = 0;
    for (; bootFileName[i] != 0; i++)
    {
        char c = name[i];
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
        if (c != bootFileName[i])
            return false;
    }
    return name[i] == 0;
}

/// @brief Checks the structure of a cheat list passed by the launcher.
static bool isValidCheatList(const pload_cheats_t* cheats)
{
    if (cheats->length < 8 || cheats->length > 0x10000 || (cheats->length & 3) ||
        cheats->numberOfCheats > (cheats->length - 8) / 4)
        return false;
    u32 position = 8;
    for (u32 i = 0; i < cheats->numberOfCheats; i++)
    {
        if (cheats->length - position < 4)
            return false;
        u32 size = *(const u32*)((const u8*)cheats + position);
        if ((size & 7) || size > cheats->length - position - 4)
            return false;
        position += 4 + size;
    }
    return position == cheats->length;
}

/// @brief Copies the DLDI driver of the launcher to the memory after the mailbox. It stays relocated for its address
///        in the launcher. The driver may overlap the mailbox or the copy (the WRFUxxed exploit keeps it at
///        0x02000100), so it is copied with memmove and before the mailbox is cleared.
static const void* copyDldiDriver(u32& copySize)
{
    copySize = 0;
    auto driver = (const dldi_header_t*)gLoaderHeader.dldiDriver;
    if (!driver || driver->dldiMagic != DLDI_MAGIC || driver->driverSize < 7 || driver->driverSize > 15)
        return nullptr;
    u32 size = 1u << driver->driverSize;
    void* copy = reserve(size);
    if (!copy)
        return nullptr;
    memmove(copy, driver, size);
    copySize = size;
    return copy;
}

/// @brief Copies the cheats passed by the launcher to the mailbox. After a soft reset of the game, Pico Loader passes
///        back the cheat list of the parasite: then only the enabled cheats after the marker are kept, without those of
///        the locked values, which end with the cheat search of the game.
static void copyLauncherCheats(parasite_mailbox_t* box)
{
    auto cheats = gLoaderHeader.v3.cheats;
    if (!cheats)
        return;
    auto list = (const cheat_menu_list_header_t*)cheats;
    if (cheats->length >= sizeof(*list) && cheats->numberOfCheats >= 1 &&
        list->markerLength == CHEAT_MENU_MARKER_LENGTH && list->marker[1] == CHEAT_MENU_LIST_MAGIC0 &&
        list->marker[3] == CHEAT_MENU_LIST_MAGIC1 && list->marker[5] >= sizeof(*list) &&
        list->marker[5] <= list->length && list->length - list->marker[5] >= sizeof(cheat_menu_resident_t))
    {
        u32 lockCheats = cheatMenuList_getLockCheatCount(list);
        u32 lockCheatsSize = lockCheats * CHEAT_SEARCH_LOCK_CHEAT_SIZE;
        auto first = (const u8*)(list + 1) + lockCheatsSize;
        u32 room = list->marker[5] - sizeof(*list) - lockCheatsSize;
        u32 size = 0;
        u32 count = 0;
        while (count < list->numberOfCheats - 1 - lockCheats && room - size >= 4)
        {
            u32 cheatLength = *(const u32*)(first + size);
            if ((cheatLength & 7) || cheatLength > room - size - 4)
                break;
            size += 4 + cheatLength;
            count++;
        }
        auto copy = count != 0 ? (pload_cheats_t*)reserve(8 + size) : nullptr;
        if (copy)
        {
            copy->length = 8 + size;
            copy->numberOfCheats = count;
            memcpy(&copy->firstCheat, first, size);
            box->launcherCheats = copy;
        }
    }
    else if (isValidCheatList(cheats))
    {
        void* copy = reserve(cheats->length);
        if (copy)
        {
            memcpy(copy, cheats, cheats->length);
            box->launcherCheats = copy;
        }
    }
}

/// @brief Decompresses the BLZ-compressed arm9 binary at \p data in place. The output must fit in the scratch area,
///        so it never overwrites the load addresses of the game.
/// @param data The arm9 binary, at \see PARASITE_SCRATCH_ADDRESS.
/// @param inputSize The size of the arm9 binary.
/// @param endOffset The offset of the end of the compressed data, from the module params.
/// @param outputSize Receives the size of the decompressed binary.
/// @return True on success, false if the compressed data is invalid.
static bool decompress(u8* data, u32 inputSize, u32 endOffset, u32& outputSize)
{
    outputSize = inputSize;
    if (endOffset == 0)
        return true;
    if (endOffset < 8 || endOffset > inputSize)
        return false;
    u32 footer = *(u32*)(data + endOffset - 8);
    u32 extraSize = *(u32*)(data + endOffset - 4);
    if (extraSize == 0)
        return true; // a decompressed rom hack
    u32 headerSize = footer >> 24;
    u32 packedSize = footer & 0xFFFFFF;
    if (extraSize > PARASITE_SCRATCH_SIZE - endOffset || headerSize < 8 || headerSize > packedSize ||
        packedSize > endOffset)
        return false;
    u32 source = endOffset - headerSize;
    u32 stop = endOffset - packedSize;
    u32 destination = endOffset + extraSize;
    outputSize = destination;
    while (source > stop)
    {
        u8 flags = data[--source];
        for (u32 mask = 0x80; mask != 0 && source > stop; mask >>= 1)
        {
            if (flags & mask)
            {
                // A copy of 3-18 bytes from 3-4098 bytes higher in the output, which is decompressed from the end.
                if (source - stop < 2)
                    return false;
                u32 high = data[--source];
                u32 low = data[--source];
                u32 distance = (((high & 0xF) << 8) | low) + 3;
                u32 length = (high >> 4) + 3;
                if (destination < stop + length || destination + distance > outputSize)
                    return false;
                while (length--)
                {
                    destination--;
                    data[destination] = data[destination + distance];
                }
            }
            else
            {
                if (destination <= stop)
                    return false;
                data[--destination] = data[--source];
            }
        }
    }
    return destination == stop;
}

/// @brief Reads the first 512 bytes of the rom header of the game.
static bool readRomHeader(void* header)
{
    FIL file;
    if (f_open(&file, gLoaderHeader.loadParams.romPath, FA_READ) != FR_OK)
        return false;
    bool ok = readAt(&file, 0, header, 512);
    f_close(&file);
    return ok;
}

/// @brief Loads the animated icon from a banner that has one. Returns false if the icon does not move.
static bool loadIconAnimation(FIL* file, u32 bannerOffset, parasite_icon_animation_t* animation)
{
    // The checksums of the versions of the banner are at 2, 4, 6 and 8.
    u16 header[5];
    return readAt(file, bannerOffset, header, sizeof(header)) && header[0] == 0x0103 &&
        readAt(file, bannerOffset + 0x1240, animation, sizeof(*animation)) &&
        crc16_update(0xFFFF, (const u8*)animation, sizeof(*animation)) == header[4] &&
        PARASITE_ICON_FRAMES(animation->sequence[0]) != 0 && PARASITE_ICON_FRAMES(animation->sequence[1]) != 0;
}

/// @brief Loads the icon and the title of the game for the status screen, if the rom has a banner.
static void loadBanner(parasite_mailbox_t* box, const nds_header_ntr_t* romHeader)
{
    FIL file;
    if (romHeader->bannerOffset == 0 || f_open(&file, gLoaderHeader.loadParams.romPath, FA_READ) != FR_OK)
        return;
    // The tiles, the palette and the titles (Japanese, English, ...) follow a header of 32 bytes.
    const u32 tilesOffset = romHeader->bannerOffset + 0x20;
    const u32 paletteOffset = romHeader->bannerOffset + 0x220;
    const u32 titleOffset = romHeader->bannerOffset + 0x340;
    auto& banner = box->banner;
    bool loaded = readAt(&file, tilesOffset, banner.iconTiles, sizeof(banner.iconTiles)) &&
        readAt(&file, paletteOffset, banner.iconPalette, sizeof(banner.iconPalette)) &&
        readAt(&file, titleOffset, banner.title, sizeof(banner.title));
    box->iconAnimated = loaded && loadIconAnimation(&file, romHeader->bannerOffset, &box->iconAnimation);
    f_close(&file);
    if (loaded)
        box->bannerLoaded = true;
}

/// @brief Returns whether the game uses almost all of its arm7 main memory arena. Pico Loader places the cheat list
///        at the start of this arena, so with any cheat list, even a single small cheat, the arm7 of the game runs out
///        of memory and the game crashes at boot. The arm7 code is the same as in games that work, so this cannot be
///        told from the game's code: the games are listed by the first three characters of their game code.
static bool isArm7ArenaFull(const nds_header_ntr_t* romHeader)
{
    static const char* const sGames[] =
    {
        "ADM", // Animal Crossing: Wild World (all regions; the arm7 arena starts at 0x027FA734)
    };
    for (auto game : sGames)
    {
        if (memcmp(&romHeader->gameCode, game, 3) == 0)
            return true;
    }
    return false;
}

/// @brief Returns whether the cheat menu can hook the game: its arm9 binary, decompressed if needed, contains
///        OS_IrqHandler in one of the known variants.
static bool isGameSupported(const nds_header_ntr_t* romHeader)
{
    FIL file;
    if (f_open(&file, gLoaderHeader.loadParams.romPath, FA_READ) != FR_OK)
        return false;
    auto data = (u32*)PARASITE_SCRATCH_ADDRESS;
    u32 size = romHeader->arm9Size;
    bool loaded = size >= 36 && size <= PARASITE_SCRATCH_SIZE && readAt(&file, romHeader->arm9RomOffset, data, size);
    f_close(&file);
    int moduleParams = loaded ? gameScanner_findModuleParams(data, size / 4) : -1;
    if (moduleParams < 0)
        return false;
    u32 compressedEnd = ((const game_scanner_module_params_t*)(data + moduleParams))->compressedEnd;
    if (compressedEnd != 0 && (compressedEnd < romHeader->arm9LoadAddress ||
        !decompress((u8*)data, size, compressedEnd - romHeader->arm9LoadAddress, size)))
        return false;
    u32 continueWords;
    return gameScanner_findIrqHandler(data, size / 4, &continueWords) >= 0;
}

/// @brief Returns the address where Pico Loader places the cheat list in DSi mode, or 0 if it cannot be determined. Pico
///        Loader finds OS_GetInitArenaLo in the arm7 binary of the game in the same way (OsGetInitArenaLoPatch.cpp).
static u32 findDsiModeListAddress(const nds_header_ntr_t* romHeader)
{
    // Each variant of the function: four words of its code, their offset in the function and the offset of the start of
    // the arm7 WRAM arena in its literals. The start of the arm7 main memory arena is the word before it.
    static const struct { u32 pattern[4]; u8 patternOffset; u8 wramArenaOffset; } sVariants[] =
    {
        { { 0xE59F1018, 0xE3A0050E, 0xE351050E, 0x81A00001 }, 0x34, 0x54 },
        { { 0xE3A0050E, 0xE59F1014, 0xE351050E, 0x81A00001 }, 0x34, 0x54 },
        { { 0xE59F101C, 0xE3A0050E, 0xE351050E, 0x81A00001 }, 0x3C, 0x60 },
        { { 0xD0042801, 0xD0042807, 0xD0092808, 0x4809E00F }, 0, 0x38 },
        { { 0x2801B508, 0x2807D004, 0x2808D006, 0xE010D00A }, 0, 0x40 }
    };
    FIL file;
    if (f_open(&file, gLoaderHeader.loadParams.romPath, FA_READ) != FR_OK)
        return 0;
    auto data = (u32*)PARASITE_SCRATCH_ADDRESS;
    u32 size = romHeader->arm7Size;
    bool loaded = size <= PARASITE_SCRATCH_SIZE && readAt(&file, romHeader->arm7RomOffset, data, size);
    f_close(&file);
    if (!loaded)
        return 0;
    for (auto& variant : sVariants)
    {
        int index = gameScanner_findPattern(data, size / 4, variant.pattern, 4);
        if (index < 0)
            continue;
        u32 function = index * 4 - variant.patternOffset;
        if (index * 4 < variant.patternOffset || function + variant.wramArenaOffset + 4 > size)
            return 0;
        u32 wramArena = data[(function + variant.wramArenaOffset) / 4];
        u32 address = data[(function + variant.wramArenaOffset) / 4 - 1] | 0x800000;
        // Pico Loader puts its own arm7 code before the list if there is no room for it in the arm7 WRAM.
        if (0x0380F780 - wramArena - 0x2100 < 0x800)
            address += 0x800;
        return address >= PARASITE_DSI_LIST_START && address < PARASITE_DSI_LIST_END ? address : 0;
    }
    return 0;
}

/// @brief Returns the room for enabled cheats in the cheat list for a game in DSi mode, where the list must end before
///        the memory that the arm9 and the arm7 share. That memory starts 12 KB earlier than in DS mode, so a list with
///        the full room can be too long.
/// @param listAddress The address of the list (\see findDsiModeListAddress).
/// @param otherSize The size of everything else in the list.
/// @param wantedSize The full room.
/// @param minimumSize The smallest room that is useful.
static u32 limitActiveCheatsSize(u32 listAddress, u32 otherSize, u32 wantedSize, u32 minimumSize)
{
    otherSize += 32 + 512; // the alignment of the resident part, and the save buffer of Pico Loader after the list
    // If the list does not fit, it replaces the start of the shared memory (\see PARASITE_DSI_LIST_END).
    for (u32 end : { PARASITE_DSI_SHARED_MEMORY, PARASITE_DSI_LIST_END })
    {
        u32 size = listAddress + otherSize < end ? (end - listAddress - otherSize) & ~3 : 0;
        if (size >= wantedSize)
            return wantedSize;
        if (size >= minimumSize)
            return size;
    }
    return minimumSize;
}

/// @brief Returns whether the game can use the Wi-Fi connections for games in DSi mode. It cannot use them in DS mode,
///        but the mode may still change on the status screen.
static bool isDsiGame(const parasite_mailbox_t* box)
{
    return box->romUnitCode & NDS_HEADER_UNIT_CODE_SUPPORTS_DSI_MODE;
}

/// @brief Builds the menu image: the menu code, followed by the touch hook and, at a sector boundary, by the cheat menu
///        data of the game.
static const u8* buildMenuImage(const CheatDatabase& database, const pload_cheats_t* processedCheats, u32& imageSize)
{
    auto menu = (const cheat_menu_image_header_t*)cheatMenu_bin;
    u32 touchHookOffset = align32(menu->totalSize);
    u32 dataOffset = alignToSector(touchHookOffset + touchScreen_getHookSize());
    imageSize = alignToSector(dataOffset + database.GetImageDataSize());
    auto image = (u8*)reserve(imageSize);
    if (!image)
        return nullptr;
    // The zero-initialized data of the menu is part of the image, so it is cleared every time the image is loaded.
    memset(image, 0, imageSize);
    memcpy(image, cheatMenu_bin, cheatMenu_bin_size);
    ((cheat_menu_image_header_t*)image)->dataOffset = dataOffset;
    ((cheat_menu_image_header_t*)image)->touchHookOffset = touchHookOffset;
    touchScreen_writeHook(image + touchHookOffset);
    database.WriteImageData((cheat_menu_data_t*)(image + dataOffset), processedCheats);
    return image;
}

/// @brief Writes the part of the marker cheat that runs the DNS hook, which must be after it.
static void setHookCall(u32* call, const void* hook)
{
    u32 distance = (const u8*)hook - (const u8*)&call[2] - 8;
    call[0] = CHEAT_MENU_RUN_CODE_OPCODE;
    call[1] = 8;
    call[2] = 0xEA000000 | (distance >> 2); // b hook
    call[3] = 0xE12FFF1E; // bx lr
}

/// @brief Builds the cheat list for the real Pico Loader: the marker, the launcher cheats as they are (Pico Loader
///        preprocesses them), room to turn on more cheats, the resident part with the DLDI driver, and room
///        for the DNS hook if the console has a Wi-Fi connection (\see installDnsHook).
/// @param dsiModeAddress The address of the list if the game starts in DSi mode, or 0 (\see findDsiModeListAddress).
static cheat_menu_list_header_t* buildCheatList(const parasite_mailbox_t* box, u32 activeCheatsSize, u32 imageSize,
    u32 dsiModeAddress)
{
    auto launcherCheats = (const pload_cheats_t*)box->launcherCheats;
    auto driver = (const dldi_header_t*)box->dldiDriver;
    // Only the used part of the driver is copied, with its bss as the launcher left it.
    u32 driverEnd = driver->driverEndAddress > driver->bssEndAddress ? driver->driverEndAddress :
        driver->bssEndAddress;
    u32 driverSize = driverEnd > driver->driverStartAddress &&
        driverEnd - driver->driverStartAddress <= box->dldiDriverSize ? driverEnd - driver->driverStartAddress :
        box->dldiDriverSize;
    auto blob = (const cheat_menu_resident_t*)resident_bin;
    u32 dldiOffset = align32(blob->totalSize);
    u32 residentSize = dldiOffset + align32(driverSize);
    if (box->wifiConnectionCount != 0)
        residentSize += align32(wifiSettings_getDnsHookSize());
    if (dsiModeAddress != 0)
    {
        u32 minimumSize = (launcherCheats ? launcherCheats->length - 8 : 0) + PARASITE_MIN_FREE_CHEATS_SIZE +
            CHEAT_SEARCH_MAX_LOCKS * CHEAT_SEARCH_LOCK_CHEAT_SIZE;
        if (minimumSize > activeCheatsSize)
            minimumSize = activeCheatsSize;
        activeCheatsSize = limitActiveCheatsSize(dsiModeAddress, sizeof(cheat_menu_list_header_t) + residentSize,
            activeCheatsSize, minimumSize);
    }
    u32 residentOffset = align32(sizeof(cheat_menu_list_header_t) + activeCheatsSize);
    u32 length = residentOffset + residentSize;
    auto list = (cheat_menu_list_header_t*)reserve(length);
    if (!list)
        return nullptr;
    memset(list, 0, length);
    list->length = length;
    list->numberOfCheats = 1;
    list->markerLength = CHEAT_MENU_MARKER_LENGTH;
    const u32 marker[8] =
    {
        CHEAT_MENU_MARKER_OPCODE, CHEAT_MENU_LIST_MAGIC0, CHEAT_MENU_MARKER_OPCODE, CHEAT_MENU_LIST_MAGIC1,
        CHEAT_MENU_MARKER_OPCODE, residentOffset, CHEAT_MENU_MARKER_OPCODE, residentSize
    };
    memcpy(list->marker, marker, sizeof(marker));
    list->touchCall[0] = CHEAT_MENU_RUN_CODE_OPCODE;
    list->touchCall[1] = 8;
    list->touchCall[2] = CHEAT_MENU_TOUCH_CALL_RETURN;
    list->dnsCall[0] = CHEAT_MENU_MARKER_OPCODE;
    list->dnsCall[2] = CHEAT_MENU_MARKER_OPCODE;
    if (launcherCheats)
    {
        memcpy(list + 1, &launcherCheats->firstCheat, launcherCheats->length - 8);
        list->numberOfCheats += launcherCheats->numberOfCheats;
    }
    u8* resident = (u8*)list + residentOffset;
    memcpy(resident, resident_bin, resident_bin_size);
    auto header = (cheat_menu_resident_t*)resident;
    header->dldiOffset = dldiOffset;
    header->imageSectors = imageSize / CHEAT_MENU_SECTOR_SIZE;
    header->hotkey = box->hotkey;
    memcpy(resident + dldiOffset, driver, driverSize);
    return list;
}

/// @brief Adds the DNS hook at the end of the cheat list, if a DNS server was chosen on the status screen and the
///        console has a Wi-Fi connection. Otherwise its room is removed from the list.
static void installDnsHook(const parasite_mailbox_t* box)
{
    if (!box->installCheatMenu || box->wifiConnectionCount == 0)
        return;
    auto list = (cheat_menu_list_header_t*)box->cheatList;
    u32 hookSize = align32(wifiSettings_getDnsHookSize());
    if (box->dnsServer == DNS_SERVER_CONSOLE)
    {
        list->length -= hookSize;
        list->marker[7] -= hookSize;
        return;
    }
    u32 dns = dnsServer_getAddress(box->dnsServer, box->dnsCustomAddress);
    u8* hook = (u8*)list + list->length - hookSize;
    wifiSettings_writeDnsHook(hook, dns, isDsiGame(box));
    setHookCall(list->dnsCall, hook);
}

/// @brief Stores the sector runs of the first \p sectors sectors of the open file in \p runs, which has room for
///        CHEAT_MENU_MAX_FILE_RUNS runs, from the cluster map of the file. Returns false if the file is too fragmented
///        or too short.
static bool getFileRuns(FIL* file, u32 sectors, cheat_menu_sector_run_t* runs, u32& runCount)
{
    DWORD clusterMap[1 + 2 * CHEAT_MENU_MAX_FILE_RUNS + 1];
    clusterMap[0] = sizeof(clusterMap) / sizeof(clusterMap[0]);
    file->cltbl = clusterMap;
    FRESULT result = f_lseek(file, CREATE_LINKMAP);
    file->cltbl = nullptr;
    if (result != FR_OK)
        return false;
    const FATFS* fs = file->obj.fs;
    runCount = 0;
    for (const DWORD* fragment = &clusterMap[1]; fragment[0] != 0 && sectors != 0; fragment += 2)
    {
        u32 count = fragment[0] * fs->csize;
        if (count > sectors)
            count = sectors;
        auto& run = runs[runCount++];
        run.sector = fs->database + (fragment[1] - 2) * fs->csize;
        run.count = count;
        sectors -= count;
    }
    return sectors == 0;
}

/// @brief Returns the size of the cheat menu file: the menu image, as many bytes for the game's code that the image
///        replaces while the menu is open, and the tiles that the menu replaces.
static u32 getMenuFileSize(u32 imageSize)
{
    return 2 * imageSize + CHEAT_MENU_VRAM_SECTORS * CHEAT_MENU_SECTOR_SIZE;
}

/// @brief Writes the menu image to the cheat menu file, which gets its full size, and stores the sector runs of the
///        file in the resident part.
static bool writeMenuFile(const u8* image, u32 imageSize, cheat_menu_resident_t* resident)
{
    FIL file;
    if (f_open(&file, CHEAT_MENU_FILE_PATH, FA_OPEN_ALWAYS | FA_READ | FA_WRITE) != FR_OK)
        return false;
    UINT written;
    u32 fileSize = getMenuFileSize(imageSize);
    bool ok = (f_size(&file) >= fileSize || (f_lseek(&file, fileSize) == FR_OK && f_tell(&file) == fileSize)) &&
        f_lseek(&file, 0) == FR_OK && f_write(&file, image, imageSize, &written) == FR_OK && written == imageSize &&
        f_sync(&file) == FR_OK &&
        getFileRuns(&file, fileSize / CHEAT_MENU_SECTOR_SIZE, resident->fileRuns, resident->fileRunCount);
    f_close(&file);
    return ok;
}

/// @brief Returns whether the sd card has at least \p bytes free bytes.
static bool hasFreeSpace(u32 bytes)
{
    DWORD clusters;
    FATFS* fs;
    return f_getfree("fat:", &clusters, &fs) == FR_OK && clusters * fs->csize > bytes / CHEAT_MENU_SECTOR_SIZE;
}

/// @brief Opens the cheat search file, creates it with its full size if needed, clears the search of the previous
///        game and stores its sector runs in the cheat menu data. The file only grows if the sd card keeps room for the
///        cheat menu file and a save file, since the cheat search is optional. Returns false if the file cannot be
///        prepared or is too fragmented.
static bool openSearchFile(cheat_menu_data_t* data, u32 imageSize)
{
    const u32 fileSize = CHEAT_SEARCH_FILE_SECTORS * CHEAT_MENU_SECTOR_SIZE;
    FIL file;
    if (f_open(&file, CHEAT_SEARCH_FILE_PATH, FA_OPEN_ALWAYS | FA_READ | FA_WRITE) != FR_OK)
        return false;
    bool sized = f_size(&file) >= fileSize;
    if (!sized && hasFreeSpace(fileSize - f_size(&file) + getMenuFileSize(imageSize) + SEARCH_FILE_FREE_SPACE))
    {
        // A new file is allocated in one piece if possible. Its content does not matter: the menu only reads what it
        // wrote.
        sized = (f_size(&file) == 0 && f_expand(&file, fileSize, 1) == FR_OK) ||
            (f_lseek(&file, fileSize) == FR_OK && f_tell(&file) == fileSize);
    }
    auto zeros = (u8*)malloc(CHEAT_MENU_SECTOR_SIZE);
    bool ok = false;
    if (sized && zeros)
    {
        memset(zeros, 0, CHEAT_MENU_SECTOR_SIZE);
        UINT written;
        ok = f_lseek(&file, 0) == FR_OK && f_write(&file, zeros, CHEAT_MENU_SECTOR_SIZE, &written) == FR_OK &&
            written == CHEAT_MENU_SECTOR_SIZE && f_sync(&file) == FR_OK &&
            getFileRuns(&file, CHEAT_SEARCH_FILE_SECTORS, data->searchRuns, data->searchRunCount);
    }
    free(zeros);
    f_close(&file);
    return ok;
}

/// @brief Prepares the cheat search file for the menu. The cheat search is optional: if the file cannot be prepared,
///        the menu has no cheat search and the sd card keeps its free space.
static void prepareSearchFile(cheat_menu_data_t* data, u32 imageSize)
{
    if (openSearchFile(data, imageSize))
        return;
    // A file that is too fragmented is created again, in one piece if possible.
    data->searchRunCount = 0;
    if (f_unlink(CHEAT_SEARCH_FILE_PATH) == FR_OK && openSearchFile(data, imageSize))
        return;
    data->searchRunCount = 0;
    f_unlink(CHEAT_SEARCH_FILE_PATH);
}

/// @brief Prepares the cheat menu of the game and stores the cheat list in the mailbox. Returns why the cheat menu
///        cannot be installed, or \see PARASITE_ERROR_NONE.
static u32 prepareCheatMenu(parasite_mailbox_t* box, const u8* romHeader)
{
    if (!isGameSupported((const nds_header_ntr_t*)romHeader))
        return PARASITE_ERROR_GAME_UNSUPPORTED;

    CheatDatabase database;
    auto launcherCheats = (const pload_cheats_t*)box->launcherCheats;
    database.Load(romHeader, launcherCheats, PARASITE_MAX_ACTIVE_CHEATS_SIZE);

    // The launcher cheats that are not in the database are stored in the menu image, preprocessed like Pico Loader
    // does, so that the menu can copy them to the cheat list as they are.
    pload_cheats_t* processedCheats = nullptr;
    if (launcherCheats)
    {
        processedCheats = (pload_cheats_t*)malloc(launcherCheats->length);
        if (!processedCheats)
            return PARASITE_ERROR_OUT_OF_MEMORY;
        memcpy(processedCheats, launcherCheats, launcherCheats->length);
        auto cheat = &processedCheats->firstCheat;
        for (u32 i = 0; i < processedCheats->numberOfCheats; i++)
        {
            CheatPreprocessor().PreprocessCheat(cheat);
            cheat = (pload_cheat_t*)((u8*)cheat + 4 + cheat->length);
        }
    }
    u32 imageSize;
    const u8* image = buildMenuImage(database, processedCheats, imageSize);
    free(processedCheats);
    if (!image)
        return PARASITE_ERROR_OUT_OF_MEMORY;
    auto data = (cheat_menu_data_t*)(image + ((const cheat_menu_image_header_t*)image)->dataOffset);
    prepareSearchFile(data, imageSize);
    // Without cheats, the menu has nothing to offer if the cheat search is not available either.
    if (database.GetCheatCount() == 0 && data->searchRunCount == 0)
        return PARASITE_ERROR_NO_SEARCH_FILE;
    // The cheat list also has room for the cheats of the values that the cheat search locks.
    u32 activeCheatsSize = database.GetActiveCheatsSize() + CHEAT_SEARCH_MAX_LOCKS * CHEAT_SEARCH_LOCK_CHEAT_SIZE;
    auto header = (const nds_header_ntr_t*)romHeader;
    u32 dsiModeAddress = box->consoleInDsiMode && isDsiGame(box) ? findDsiModeListAddress(header) : 0;
    auto list = buildCheatList(box, activeCheatsSize, imageSize, dsiModeAddress);
    if (!list)
        return PARASITE_ERROR_OUT_OF_MEMORY;
    auto resident = (cheat_menu_resident_t*)((u8*)list + list->marker[5]);
    if (!writeMenuFile(image, imageSize, resident))
        return PARASITE_ERROR_MENU_FILE;
    box->cheatList = list;
    box->cheatCount = database.GetCheatCount();
    return PARASITE_ERROR_NONE;
}

extern "C" void loaderMain()
{
    // Some launchers start the arm7 part while their arm9 still runs from main memory: the WRFUxxed exploit (DSi)
    // jumps to the arm7 before the arm9, and its code and DLDI driver are at 0x02000100, where the mailbox is. Main
    // memory may only change once the arm9 part runs.
    parasite_waitSync(PARASITE_SYNC_ARM9_STARTED);

    // Copy what the launcher passed before the arm9 part may change any mappings or memory.
    u32 dldiDriverSize;
    const void* dldiDriver = copyDldiDriver(dldiDriverSize);
    auto box = (parasite_mailbox_t*)PARASITE_MAILBOX_ADDRESS;
    memset(box, 0, sizeof(*box));
    box->dldiDriver = dldiDriver;
    box->dldiDriverSize = dldiDriverSize;
    box->hotkey = CHEAT_MENU_DEFAULT_HOTKEY;
    static_assert(sizeof(gLoaderHeader) <= sizeof(box->launcherHeader));
    memcpy(box->launcherHeader, &gLoaderHeader, sizeof(gLoaderHeader));
    box->passThrough = isBootFile(gLoaderHeader.loadParams.romPath, sizeof(gLoaderHeader.loadParams.romPath));
    copyLauncherCheats(box);
    parasite_sendSync(PARASITE_SYNC_LAUNCHER_DATA_COPIED);
    parasite_waitSync(PARASITE_SYNC_CARD_TO_ARM7);
    heap_init();
    __libc_init_array();

    // The sd card, with a working copy of the DLDI driver that is relocated for its address in the heap.
    if (gLoaderHeader.bootDrive != PLOAD_BOOT_DRIVE_DLDI || !box->dldiDriver)
        fail(PARASITE_ERROR_NO_DLDI);
    auto workDriver = (dldi_header_t*)malloc(box->dldiDriverSize);
    if (!workDriver)
        fail(PARASITE_ERROR_NO_DLDI);
    memcpy(workDriver, box->dldiDriver, box->dldiDriverSize);
    DldiDriver disk(workDriver);
    disk.Relocate();
    disk.PrepareForUse();
    gDiskDriver = &disk;
    if (!disk.Startup() || f_mount(&gFatFs, "fat:", 1) != FR_OK)
        fail(PARASITE_ERROR_SD_CARD);
    f_chdrive("fat:");
    parasite_settings_t settings = { };
    if (!box->passThrough)
    {
        deleteOldFiles();
        f_mkdir(PARASITE_FOLDER_PATH); // fails if the folder exists already
        settings = parasiteSettings_load();
    }

    // What the status screen shows about the game: its banner and the mode that was last chosen for it.
    alignas(4) u8 romHeader[512];
    bool headerRead = false;
    parasite_mode_entry_t modeEntry = { 0, 0 };
    bool savedStartInDsMode = false;
    if (!box->passThrough)
    {
        headerRead = readRomHeader(romHeader);
        // Everything after this, the real Pico Loader and the game included, runs like on a DS.
        if (settings.forceDsMode && box->consoleInDsiMode)
        {
            dsMode_switchArm7(headerRead ? ((const nds_header_ntr_t*)romHeader)->gameCode : 0);
            box->consoleInDsiMode = false;
        }
        if (headerRead)
        {
            auto header = (const nds_header_ntr_t*)romHeader;
            loadBanner(box, header);
            modeEntry = getModeEntry(header);
            savedStartInDsMode = PARASITE_SUPPORTS_BOTH_MODES(header->unitCode) && loadStartInDsMode(modeEntry);
            box->startInDsMode = savedStartInDsMode;
            box->romUnitCode = header->unitCode;
        }
    }

    // The real Pico Loader.
    box->step = PARASITE_STEP_REAL_LOADER;
    box->realLoader7 = loadFile(PARASITE_REAL_LOADER7_PATH, REAL_LOADER7_MAX_SIZE, box->realLoader7Size);
    box->realLoader9 = loadFile(PARASITE_REAL_LOADER9_PATH, REAL_LOADER9_MAX_SIZE, box->realLoader9Size);
    if (!box->realLoader7 || !box->realLoader9 || box->realLoader7Size < sizeof(pload_header7_t))
        fail(PARASITE_ERROR_REAL_LOADER);

    // The cheat menu, except for the boot file of the DSpico. The combination and the DNS server are loaded before the
    // step changes, since the status screen shows them from this step on.
    if (!box->passThrough)
    {
        box->hotkey = loadHotkey();
        wifiSettings_loadDns(box);
        box->wifiConnectionCount = wifiSettings_countConnections(isDsiGame(box));
        touchScreen_start(box->consoleInDsiMode);
    }
    box->step = PARASITE_STEP_CHEAT_MENU;
    if (!box->passThrough)
    {
        if (!settings.parasiteOn)
            box->error = PARASITE_ERROR_TURNED_OFF;
        else if (!headerRead)
            box->error = PARASITE_ERROR_GAME_UNSUPPORTED;
        else if (isArm7ArenaFull((const nds_header_ntr_t*)romHeader))
        {
            // The launcher cheats would crash the game as well, so it starts without any cheats.
            box->error = PARASITE_ERROR_NO_GAME_MEMORY;
            box->launcherCheats = nullptr;
        }
        else
            box->error = prepareCheatMenu(box, romHeader);
        box->installCheatMenu = box->error == PARASITE_ERROR_NONE;
    }
    parasite_sendSync(PARASITE_SYNC_PREPARED);
    bool touchScreenRead = false;
    while (parasite_receivedSync() != PARASITE_SYNC_ARM9_DECIDED)
    {
        // X is only in REG_KEYXY of the arm7 (0 while held). On the status screen, it stops the countdown.
        box->heldKeyX = ~*(vu16*)0x04000136 & 1;
        // The touch screen is read once per frame.
        bool vblank = REG_VCOUNT >= FIRST_VBLANK_LINE;
        if (vblank && !touchScreenRead && !box->passThrough)
            box->touchState = touchScreen_read();
        touchScreenRead = vblank;
        if (box->hotkeyStatus == PARASITE_HOTKEY_SAVE)
            saveHotkey(box);
    }

    // The mode and the DNS server that were chosen on the status screen.
    bool startInDsMode = box->startInDsMode;
    if (startInDsMode != savedStartInDsMode)
        saveStartInDsMode(modeEntry, startInDsMode);
    if (!box->passThrough)
    {
        wifiSettings_saveDns(box);
        installDnsHook(box);
    }
    if (box->switchToDsMode)
        dsMode_switchArm7(modeEntry.gameCode);

    // The arm9 part now maps VRAM C and D, where this code runs, to itself to copy the real Pico Loader there. A small
    // stub in arm7 WRAM waits for it and jumps to the real Pico Loader (handoff.s). From here on, no code in VRAM may
    // run.
    memcpy((void*)HANDOFF_STUB_ADDRESS, arm7HandoffStart, arm7HandoffEnd - arm7HandoffStart);
    auto realHeader = (const pload_header7_t*)box->realLoader7;
    ((void (*)(void*))HANDOFF_STUB_ADDRESS)(realHeader->entryPoint);
    while (true);
}
