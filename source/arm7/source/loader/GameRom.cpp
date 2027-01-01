#include "common.h"
#include <string.h>
#include "GameScanner.h"
#include "ParasiteDefinitions.h"
#include "wifiCrc.h"
#include "FileHelpers.h"
#include "GameRom.h"

extern FATFS gFatFs;

/// @brief Opens the ROM to read it. After a soft reset there is no path, so the file object is initialized with the
///        location of the ROM on the SD card, as Pico Loader does (NdsLoader.cpp).
static bool openRom(FIL* file)
{
    auto box = (parasite_mailbox_t*)PARASITE_MAILBOX_ADDRESS;
    if (!box->softReset)
    {
        if (f_open(file, gLoaderHeader.loadParams.romPath, FA_READ) != FR_OK)
            return false;
        box->romStartCluster = file->obj.sclust;
        box->romSize = f_size(file);
        return true;
    }
    memset(file, 0, sizeof(*file));
    file->obj.fs = &gFatFs;
    file->obj.id = gFatFs.id;
    file->obj.sclust = box->romStartCluster;
    file->obj.objsize = box->romSize;
    file->flag = FA_READ;
    return true;
}

/// @brief The content of \see PARASITE_ROM_PATH_PATH: where the ROM is on the SD card, to recognize it, and its path.
typedef struct
{
    u32 startCluster;
    u32 size;
    char path[sizeof(((parasite_mailbox_t*)0)->romPath)];
} rom_path_file_t;

void gameRom_findPath(parasite_mailbox_t* box)
{
    rom_path_file_t saved = { };
    FIL file;
    if (f_open(&file, PARASITE_ROM_PATH_PATH, FA_READ) == FR_OK)
    {
        if (!file_readAt(&file, 0, &saved, sizeof(saved)))
            saved = { };
        f_close(&file);
    }
    saved.path[sizeof(saved.path) - 1] = 0;
    const bool sameRom = saved.startCluster == box->romStartCluster && saved.size == box->romSize;
    if (box->softReset)
    {
        if (sameRom)
            strcpy(box->romPath, saved.path);
        return;
    }
    if (sameRom && strcmp(box->romPath, saved.path) == 0)
        return;
    saved = { box->romStartCluster, box->romSize, { } };
    strcpy(saved.path, box->romPath);
    file_replace(PARASITE_ROM_PATH_PATH, &saved, sizeof(saved));
}

bool gameRom_readHeader(void* header)
{
    FIL file;
    if (!openRom(&file))
        return false;
    bool ok = file_readAt(&file, 0, header, 512);
    f_close(&file);
    return ok;
}

/// @brief Loads the animated icon from a banner that has one. Returns false if the icon does not move.
static bool loadIconAnimation(FIL* file, u32 bannerOffset, parasite_icon_animation_t* animation)
{
    // The checksums of the versions of the banner are at 2, 4, 6 and 8.
    u16 header[5];
    return file_readAt(file, bannerOffset, header, sizeof(header)) && header[0] == 0x0103 &&
        file_readAt(file, bannerOffset + 0x1240, animation, sizeof(*animation)) &&
        crc16_update(0xFFFF, (const u8*)animation, sizeof(*animation)) == header[4] &&
        PARASITE_ICON_FRAMES(animation->sequence[0]) != 0 && PARASITE_ICON_FRAMES(animation->sequence[1]) != 0;
}

void gameRom_loadBanner(parasite_mailbox_t* box, const nds_header_ntr_t* romHeader)
{
    FIL file;
    if (romHeader->bannerOffset == 0 || !openRom(&file))
        return;
    // The tiles, the palette and the titles (Japanese, English, ...) follow a header of 32 bytes.
    const u32 tilesOffset = romHeader->bannerOffset + 0x20;
    const u32 paletteOffset = romHeader->bannerOffset + 0x220;
    const u32 titleOffset = romHeader->bannerOffset + 0x340;
    auto& banner = box->banner;
    bool loaded = file_readAt(&file, tilesOffset, banner.iconTiles, sizeof(banner.iconTiles)) &&
        file_readAt(&file, paletteOffset, banner.iconPalette, sizeof(banner.iconPalette)) &&
        file_readAt(&file, titleOffset, banner.title, sizeof(banner.title));
    box->iconAnimated = loaded && loadIconAnimation(&file, romHeader->bannerOffset, &box->iconAnimation);
    f_close(&file);
    if (loaded)
        box->bannerLoaded = true;
}

// ---- Languages ----

#define LANGUAGE_BIT(language)  (1u << GAME_LANGUAGE_##language)

/// @brief Returns the languages that a ROM can have by the region in its game code, or 0 if the region is unknown.
static u32 getRegionLanguages(u32 gameCode)
{
    switch (gameCode >> 24)
    {
        case 'J': return LANGUAGE_BIT(JAPANESE);
        case 'E': return LANGUAGE_BIT(ENGLISH) | LANGUAGE_BIT(FRENCH) | LANGUAGE_BIT(SPANISH);
        case 'T':
        case 'U': return LANGUAGE_BIT(ENGLISH);
        case 'F': return LANGUAGE_BIT(FRENCH);
        case 'D': return LANGUAGE_BIT(GERMAN);
        case 'I': return LANGUAGE_BIT(ITALIAN);
        case 'S': return LANGUAGE_BIT(SPANISH);
        case 'P':
        case 'V':
        case 'X':
        case 'Y':
        case 'Z': return LANGUAGE_BIT(ENGLISH) | LANGUAGE_BIT(FRENCH) | LANGUAGE_BIT(GERMAN) | LANGUAGE_BIT(ITALIAN) |
            LANGUAGE_BIT(SPANISH);
        default:  return 0;
    }
}

/// @brief Returns the language that a word in the name of a file or folder stands for, or 0 if it is another word.
static u32 getWordLanguage(const char* word, u32 length)
{
    static const struct { const char* word; u32 language; } sWords[] =
    {
        { "en", LANGUAGE_BIT(ENGLISH) }, { "eng", LANGUAGE_BIT(ENGLISH) }, { "english", LANGUAGE_BIT(ENGLISH) },
        { "uk", LANGUAGE_BIT(ENGLISH) }, { "us", LANGUAGE_BIT(ENGLISH) }, { "usa", LANGUAGE_BIT(ENGLISH) },
        { "fr", LANGUAGE_BIT(FRENCH) }, { "fre", LANGUAGE_BIT(FRENCH) }, { "fra", LANGUAGE_BIT(FRENCH) },
        { "french", LANGUAGE_BIT(FRENCH) },
        { "de", LANGUAGE_BIT(GERMAN) }, { "ge", LANGUAGE_BIT(GERMAN) }, { "ger", LANGUAGE_BIT(GERMAN) },
        { "deu", LANGUAGE_BIT(GERMAN) }, { "german", LANGUAGE_BIT(GERMAN) },
        { "it", LANGUAGE_BIT(ITALIAN) }, { "ita", LANGUAGE_BIT(ITALIAN) }, { "italian", LANGUAGE_BIT(ITALIAN) },
        { "es", LANGUAGE_BIT(SPANISH) }, { "sp", LANGUAGE_BIT(SPANISH) }, { "spa", LANGUAGE_BIT(SPANISH) },
        { "esp", LANGUAGE_BIT(SPANISH) }, { "spanish", LANGUAGE_BIT(SPANISH) }
    };
    for (auto& entry : sWords)
    {
        if (strncasecmp(word, entry.word, length) == 0 && entry.word[length] == 0)
            return entry.language;
    }
    return 0;
}

/// @brief Returns the languages in the name of a file or folder, whose words are separated by anything but letters.
static u32 getNameLanguages(const char* name, u32 length)
{
    u32 languages = 0;
    u32 start = 0;
    for (u32 i = 0; i <= length; i++)
    {
        const char c = i < length ? name[i] | 0x20 : 0;
        if (c >= 'a' && c <= 'z')
            continue;
        if (i != start)
            languages |= getWordLanguage(name + start, i - start);
        start = i + 1;
    }
    return languages;
}

/// @brief Returns the languages in the names of all files and folders of the ROM.
static u32 getFileLanguages(FIL* file, const nds_header_ntr_t* romHeader)
{
    // The table starts with 8 bytes per folder: the offset of its names, and for the first folder the number of
    // folders in the last two bytes.
    auto table = (const u8*)PARASITE_SCRATCH_ADDRESS;
    const u32 size = romHeader->fntSize;
    if (size < 8 || size > PARASITE_SCRATCH_SIZE || !file_readAt(file, romHeader->fntOffset, (void*)table, size))
        return 0;
    const u32 folderCount = *(const u16*)(table + 6);
    u32 languages = 0;
    for (u32 i = 0; i < folderCount && (i + 1) * 8 <= size; i++)
    {
        // Each name follows its length, which has bit 7 set for a folder. The number of the folder is after its name.
        u32 position = *(const u32*)(table + i * 8);
        while (position < size && table[position] != 0)
        {
            const u32 length = table[position] & 0x7F;
            if (length > size - position - 1)
                break;
            languages |= getNameLanguages((const char*)table + position + 1, length);
            position += 1 + length + (table[position] & 0x80 ? 2 : 0);
        }
    }
    return languages;
}

/// @brief Returns the languages whose title in the banner is not the English one.
static u32 getTitleLanguages(FIL* file, const nds_header_ntr_t* romHeader)
{
    u32 languages = 0;
    // The titles are in the order of the languages, starting with Japanese.
    u16 titles[2][128];
    const u32 firstOffset = romHeader->bannerOffset + 0x240;
    const u32 english = GAME_LANGUAGE_ENGLISH - GAME_LANGUAGE_JAPANESE;
    if (romHeader->bannerOffset == 0 || !file_readAt(file, firstOffset + english * sizeof(titles[0]), titles[0],
        sizeof(titles[0])))
        return 0;
    for (u32 i = GAME_LANGUAGE_FRENCH; i < GAME_LANGUAGE_COUNT; i++)
    {
        if (file_readAt(file, firstOffset + (i - GAME_LANGUAGE_JAPANESE) * sizeof(titles[1]), titles[1],
            sizeof(titles[1])) && titles[1][0] != 0 && memcmp(titles[0], titles[1], sizeof(titles[0])) != 0)
            languages |= 1u << i;
    }
    return languages;
}

u32 gameRom_findLanguages(const nds_header_ntr_t* romHeader)
{
    const u32 all = ((1u << GAME_LANGUAGE_COUNT) - 1) & ~LANGUAGE_BIT(CONSOLE);
    const u32 region = getRegionLanguages(romHeader->gameCode);
    // A region with a single language needs no further checks.
    if (region != 0 && (region & (region - 1)) == 0)
        return region;
    const u32 possible = region != 0 ? region : all;
    FIL file;
    if (!openRom(&file))
        return possible;
    const u32 inTitles = getTitleLanguages(&file, romHeader);
    const u32 inFiles = getFileLanguages(&file, romHeader);
    f_close(&file);
    // The names are only conclusive if they mention English and at least one other language.
    const u32 found = (inFiles | inTitles) & possible;
    const bool conclusive = (inFiles & LANGUAGE_BIT(ENGLISH)) && (inFiles & possible & ~LANGUAGE_BIT(ENGLISH));
    return conclusive ? found : possible;
}

bool gameRom_supportsDsiMode(const parasite_mailbox_t* box)
{
    return box->romUnitCode & NDS_HEADER_UNIT_CODE_SUPPORTS_DSI_MODE;
}

bool gameRom_isDsiWare(const nds_header_ntr_t* romHeader)
{
    if (!(romHeader->unitCode & NDS_HEADER_UNIT_CODE_SUPPORTS_DSI_MODE) ||
        !(romHeader->twlFlags & NDS_HEADER_TWL_FLAGS_HAS_DSI_AREA))
        return false;
    // The upper half of the title ID identifies the kind of title.
    const u32 titleIdHighOffset = 0x234;
    FIL file;
    u32 titleIdHigh;
    if (!openRom(&file))
        return false;
    bool ok = file_readAt(&file, titleIdHighOffset, &titleIdHigh, sizeof(titleIdHigh));
    f_close(&file);
    return ok && (titleIdHigh & NDS_HEADER_TITLE_ID_HIGH_DSIWARE);
}

bool gameRom_isArm7ArenaFull(const nds_header_ntr_t* romHeader)
{
    static const char* const sGames[] =
    {
        "ADM", // Animal Crossing: Wild World (all regions; the ARM7 arena starts at 0x027FA734)
    };
    for (auto game : sGames)
    {
        if (memcmp(&romHeader->gameCode, game, 3) == 0)
            return true;
    }
    return false;
}

/// @brief Decompresses the BLZ-compressed ARM9 binary at \p data in place. The output must fit in the scratch area,
///        so it never overwrites the load addresses of the game.
/// @param data The ARM9 binary, at \see PARASITE_SCRATCH_ADDRESS.
/// @param inputSize The size of the ARM9 binary.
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
        return true; // a decompressed ROM hack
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

/// @brief Loads the ARM9 binary of the game to \see PARASITE_SCRATCH_ADDRESS. Returns false if it cannot be read or is
///        too large.
/// @param moduleParams Set to the position of the parameters that the Nintendo SDK stores in it, or to -1 if there are
///                     none (\see gameScanner_findModuleParams).
static bool loadArm9(const nds_header_ntr_t* romHeader, int& moduleParams)
{
    moduleParams = -1;
    FIL file;
    if (!openRom(&file))
        return false;
    auto data = (u32*)PARASITE_SCRATCH_ADDRESS;
    const u32 size = romHeader->arm9Size;
    const bool loaded = size >= 36 && size <= PARASITE_SCRATCH_SIZE &&
        file_readAt(&file, romHeader->arm9RomOffset, data, size);
    f_close(&file);
    if (loaded)
        moduleParams = gameScanner_findModuleParams(data, size / 4);
    return loaded;
}

bool gameRom_isHomebrew(const nds_header_ntr_t* romHeader)
{
    int moduleParams;
    return loadArm9(romHeader, moduleParams) && moduleParams < 0;
}

/// @brief Whether the ARM9 binary has the function for \see gameRom_canMoveList.
static enum { MOVE_LIST_UNKNOWN, MOVE_LIST_NO, MOVE_LIST_YES } sMoveList;

/// @brief Loads the ARM9 binary like \see loadArm9, and decompresses it.
/// @param size Receives the size of the decompressed binary.
static bool loadDecompressedArm9(const nds_header_ntr_t* romHeader, int& moduleParams, u32& size)
{
    sMoveList = MOVE_LIST_NO;
    if (!loadArm9(romHeader, moduleParams) || moduleParams < 0)
        return false;
    auto data = (u32*)PARASITE_SCRATCH_ADDRESS;
    size = romHeader->arm9Size;
    const u32 loadAddress = romHeader->arm9LoadAddress;
    const u32 compressedEnd = ((const game_scanner_module_params_t*)(data + moduleParams))->compressedEnd;
    if (compressedEnd != 0 && (compressedEnd < loadAddress ||
        !decompress((u8*)data, size, compressedEnd - loadAddress, size)))
        return false;
    u32 literal;
    if (gameScanner_findArenaEnd(data, size / 4, &literal) >= 0)
        sMoveList = MOVE_LIST_YES;
    return true;
}

bool gameRom_canMoveList(const nds_header_ntr_t* romHeader)
{
    int moduleParams;
    u32 size;
    if (sMoveList == MOVE_LIST_UNKNOWN)
        loadDecompressedArm9(romHeader, moduleParams, size);
    return sMoveList == MOVE_LIST_YES;
}

void gameRom_setCanMoveList(bool canMove)
{
    sMoveList = canMove ? MOVE_LIST_YES : MOVE_LIST_NO;
}

bool gameRom_isSupported(const nds_header_ntr_t* romHeader, u32& menuMemorySize)
{
    int moduleParams;
    u32 size;
    if (!loadDecompressedArm9(romHeader, moduleParams, size))
        return false;
    auto data = (u32*)PARASITE_SCRATCH_ADDRESS;
    u32 loadAddress = romHeader->arm9LoadAddress;
    auto params = (const game_scanner_module_params_t*)(data + moduleParams);
    u32 continueWords;
    int irqHandler = gameScanner_findIrqHandler(data, size / 4, &continueWords);
    if (irqHandler < 0)
        return false;
    // The installer also stops if the autoload list is not valid.
    u32 stride = gameScanner_getAutoloadStride(params, romHeader->unitCode);
    if (params->autoloadListStart < loadAddress || params->autoloadListEnd < params->autoloadListStart ||
        params->autoloadListEnd > loadAddress + size ||
        (params->autoloadListEnd - params->autoloadListStart) % stride != 0)
        return false;
    u32 irqHandlerAddress = gameScanner_getFinalAddress(loadAddress + irqHandler * 4, data, loadAddress, params,
        stride);
    menuMemorySize = gameScanner_getMenuMemorySize(loadAddress, params, irqHandlerAddress, continueWords);
    return true;
}

u32 gameRom_findDsiModeListAddress(const nds_header_ntr_t* romHeader)
{
    // Each variant of the function: four words of its code, their offset in the function and the offset of the start of
    // the ARM7 WRAM arena in its literals. The start of the ARM7 main memory arena is the word before it.
    static const struct { u32 pattern[4]; u8 patternOffset; u8 wramArenaOffset; } sVariants[] =
    {
        { { 0xE59F1018, 0xE3A0050E, 0xE351050E, 0x81A00001 }, 0x34, 0x54 },
        { { 0xE3A0050E, 0xE59F1014, 0xE351050E, 0x81A00001 }, 0x34, 0x54 },
        { { 0xE59F101C, 0xE3A0050E, 0xE351050E, 0x81A00001 }, 0x3C, 0x60 },
        { { 0xD0042801, 0xD0042807, 0xD0092808, 0x4809E00F }, 0, 0x38 },
        { { 0x2801B508, 0x2807D004, 0x2808D006, 0xE010D00A }, 0, 0x40 }
    };
    FIL file;
    if (!openRom(&file))
        return 0;
    auto data = (u32*)PARASITE_SCRATCH_ADDRESS;
    u32 size = romHeader->arm7Size;
    bool loaded = size <= PARASITE_SCRATCH_SIZE && file_readAt(&file, romHeader->arm7RomOffset, data, size);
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
        // Pico Loader puts its own ARM7 code before the list if there is no room for it in the ARM7 WRAM.
        if (0x0380F780 - wramArena - 0x2100 < 0x800)
            address += 0x800;
        return address >= PARASITE_DSI_LIST_START && address < PARASITE_DSI_LIST_END ? address : 0;
    }
    return 0;
}
