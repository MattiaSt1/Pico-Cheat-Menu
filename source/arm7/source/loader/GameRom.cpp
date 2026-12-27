#include "common.h"
#include <string.h>
#include "GameScanner.h"
#include "ParasiteDefinitions.h"
#include "wifiCrc.h"
#include "FileHelpers.h"
#include "GameRom.h"

extern FATFS gFatFs;

/// @brief Opens the rom to read it. After a soft reset there is no path, so the file object is filled in from where the
///        rom is on the SD card, as Pico Loader does it (NdsLoader.cpp).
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

bool gameRom_supportsDsiMode(const parasite_mailbox_t* box)
{
    return box->romUnitCode & NDS_HEADER_UNIT_CODE_SUPPORTS_DSI_MODE;
}

bool gameRom_isDsiWare(const nds_header_ntr_t* romHeader)
{
    if (!(romHeader->unitCode & NDS_HEADER_UNIT_CODE_SUPPORTS_DSI_MODE) ||
        !(romHeader->twlFlags & NDS_HEADER_TWL_FLAGS_HAS_DSI_AREA))
        return false;
    // The upper half of the title ID tells the kinds of titles apart.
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
        "ADM", // Animal Crossing: Wild World (all regions; the arm7 arena starts at 0x027FA734)
    };
    for (auto game : sGames)
    {
        if (memcmp(&romHeader->gameCode, game, 3) == 0)
            return true;
    }
    return false;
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

bool gameRom_isSupported(const nds_header_ntr_t* romHeader, u32& menuMemorySize)
{
    FIL file;
    if (!openRom(&file))
        return false;
    auto data = (u32*)PARASITE_SCRATCH_ADDRESS;
    u32 size = romHeader->arm9Size;
    bool loaded = size >= 36 && size <= PARASITE_SCRATCH_SIZE &&
        file_readAt(&file, romHeader->arm9RomOffset, data, size);
    f_close(&file);
    int moduleParams = loaded ? gameScanner_findModuleParams(data, size / 4) : -1;
    if (moduleParams < 0)
        return false;
    u32 loadAddress = romHeader->arm9LoadAddress;
    auto params = (const game_scanner_module_params_t*)(data + moduleParams);
    u32 compressedEnd = params->compressedEnd;
    if (compressedEnd != 0 && (compressedEnd < loadAddress ||
        !decompress((u8*)data, size, compressedEnd - loadAddress, size)))
        return false;
    u32 continueWords;
    int irqHandler = gameScanner_findIrqHandler(data, size / 4, &continueWords);
    if (irqHandler < 0)
        return false;
    // The installer stops as well if the autoload list is not valid.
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
        // Pico Loader puts its own arm7 code before the list if there is no room for it in the arm7 WRAM.
        if (0x0380F780 - wramArena - 0x2100 < 0x800)
            address += 0x800;
        return address >= PARASITE_DSI_LIST_START && address < PARASITE_DSI_LIST_END ? address : 0;
    }
    return 0;
}
