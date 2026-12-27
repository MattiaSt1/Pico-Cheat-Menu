#include "common.h"
#include <stdlib.h>
#include <string.h>
#include "LoaderMemory.h"
#include "ParasiteDefinitions.h"
#include "TouchScreen.h"
#include "cheatMenu_bin.h"
#include "MenuFiles.h"

/// @brief Free space that the cheat search file leaves on the SD card besides the room for the cheat menu file, so that
///        the real Pico Loader can still create the save file of the game.
#define SEARCH_FILE_FREE_SPACE  0x100000

const u8* menuFiles_buildImage(const CheatDatabase& database, const pload_cheats_t* processedCheats, u32& imageSize)
{
    auto menu = (const cheat_menu_image_header_t*)cheatMenu_bin;
    u32 touchHookOffset = loaderMemory_align32(menu->totalSize);
    u32 dataOffset = loaderMemory_alignToSector(touchHookOffset + touchScreen_getHookSize());
    imageSize = loaderMemory_alignToSector(dataOffset + database.GetImageDataSize());
    auto image = (u8*)loaderMemory_reserve(imageSize);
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

/// @brief Gives the open file at least the given size. A new file is allocated in one piece if possible. Its content
///        does not matter.
static bool growFile(FIL* file, u32 size)
{
    return f_size(file) >= size || (f_size(file) == 0 && f_expand(file, size, 1) == FR_OK) ||
        (f_lseek(file, size) == FR_OK && f_tell(file) == size);
}

/// @brief Does the same as \see menuFiles_writeImage with the cheat menu file that exists, or with a new one. Returns
///        false as well if the file is too fragmented.
static bool writeMenuFile(const u8* image, u32 imageSize, cheat_menu_resident_t* resident)
{
    FIL file;
    if (f_open(&file, CHEAT_MENU_FILE_PATH, FA_OPEN_ALWAYS | FA_READ | FA_WRITE) != FR_OK)
        return false;
    UINT written;
    u32 fileSize = getMenuFileSize(imageSize);
    bool ok = growFile(&file, fileSize) &&
        f_lseek(&file, 0) == FR_OK && f_write(&file, image, imageSize, &written) == FR_OK && written == imageSize &&
        f_sync(&file) == FR_OK &&
        getFileRuns(&file, fileSize / CHEAT_MENU_SECTOR_SIZE, resident->fileRuns, resident->fileRunCount);
    f_close(&file);
    return ok;
}

bool menuFiles_writeImage(const u8* image, u32 imageSize, cheat_menu_resident_t* resident)
{
    // A file that is too fragmented is created again.
    return writeMenuFile(image, imageSize, resident) ||
        (f_unlink(CHEAT_MENU_FILE_PATH) == FR_OK && writeMenuFile(image, imageSize, resident));
}

/// @brief Returns whether the SD card has at least \p bytes free bytes.
static bool hasFreeSpace(u32 bytes)
{
    DWORD clusters;
    FATFS* fs;
    return f_getfree("fat:", &clusters, &fs) == FR_OK && clusters * fs->csize > bytes / CHEAT_MENU_SECTOR_SIZE;
}

/// @brief Opens the cheat search file, creates it with its full size if needed, clears the search of the previous
///        game and stores its sector runs in the cheat menu data. The file only grows if the SD card keeps room for the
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
        sized = growFile(&file, fileSize);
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

void menuFiles_prepareSearch(cheat_menu_data_t* data, u32 imageSize)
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

/// @brief Stores where the given file is on the SD card, or no sectors if it is missing or too fragmented.
static void locateFile(const char* path, cheat_menu_file_t& location)
{
    location.sectorCount = 0;
    FIL file;
    if (f_open(&file, path, FA_READ) != FR_OK)
        return;
    u32 sectorCount = loaderMemory_alignToSector(f_size(&file)) / CHEAT_MENU_SECTOR_SIZE;
    if (getFileRuns(&file, sectorCount, location.runs, location.runCount))
        location.sectorCount = sectorCount;
    f_close(&file);
}

void menuFiles_prepareSoftReset(cheat_menu_data_t* data, bool isDsiWare)
{
    locateFile(PARASITE_LOADER9_PATH, data->loader9);
    locateFile(PARASITE_LOADER7_PATH, data->loader7);
    data->gameRestarts = !isDsiWare;
    data->launcherExists = f_stat(PARASITE_BOOT_FILE_PATH, nullptr) == FR_OK;
}
