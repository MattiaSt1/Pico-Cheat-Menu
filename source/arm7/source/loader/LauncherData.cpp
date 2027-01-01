#include "common.h"
#include <string.h>
#include "DldiDriver.h"
#include "GameRom.h"
#include "LoaderMemory.h"
#include "ParasiteDefinitions.h"
#include "ndsHeader.h"
#include "LauncherData.h"

bool launcherData_isBootFile(const char* romPath, u32 maximumLength)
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

bool launcherData_takeConsoleReset()
{
    auto& savePath = gLoaderHeader.loadParams.savePath;
    if (strncmp(savePath, PARASITE_CONSOLE_RESET_PATH, sizeof(savePath)) != 0)
        return false;
    memset(savePath, 0, sizeof(savePath));
    return true;
}

bool launcherData_isSoftReset()
{
    return gLoaderHeader.loadParams.romPath[0] == 0 &&
        ((const nds_header_ntr_t*)PARASITE_SHARED_ROM_HEADER)->arm7EntryAddress == (u32)gLoaderHeader.entryPoint;
}

/// @brief Returns the stub if the parasite passed it to Pico Loader instead of the cheat list, or \c nullptr.
static const cheat_menu_list_stub_t* getStub()
{
    auto stub = (const cheat_menu_list_stub_t*)gLoaderHeader.v3.cheats;
    return stub && stub->length == sizeof(*stub) && stub->marker[1] == CHEAT_MENU_LIST_MAGIC0 &&
        stub->marker[3] == CHEAT_MENU_STUB_MAGIC1 ? stub : nullptr;
}

/// @brief Returns whether the installer has placed a cheat list at the address (\see parasite_getMovedListAddress).
static bool isMovedList(u32 address)
{
    return address >= PARASITE_DSI_ARENA_END - PARASITE_MOVED_LIST_MAX_SIZE && address < PARASITE_DSI_ARENA_END &&
        address % PARASITE_MOVED_LIST_ALIGNMENT == 0;
}

/// @brief Returns the cheat list if it is the one that the parasite built before a soft reset, or \c nullptr.
static const cheat_menu_list_header_t* getParasiteList()
{
    auto list = (const cheat_menu_list_header_t*)gLoaderHeader.v3.cheats;
    if (auto stub = getStub())
        list = isMovedList(stub->list) ? (const cheat_menu_list_header_t*)stub->list : nullptr;
    bool valid = list && list->length >= sizeof(*list) && list->numberOfCheats >= 1 &&
        list->markerLength == CHEAT_MENU_MARKER_LENGTH && list->marker[1] == CHEAT_MENU_LIST_MAGIC0 &&
        list->marker[3] == CHEAT_MENU_LIST_MAGIC1 && list->marker[5] >= sizeof(*list) &&
        list->marker[5] <= list->length && list->length - list->marker[5] >= sizeof(cheat_menu_resident_t);
    return valid ? list : nullptr;
}

/// @brief Returns the resident part in the cheat list of the parasite, or \c nullptr if this is not a soft reset of a
///        game with such a list.
static const cheat_menu_resident_t* getResident()
{
    auto list = launcherData_isSoftReset() ? getParasiteList() : nullptr;
    return list ? (const cheat_menu_resident_t*)((const u8*)list + list->marker[5]) : nullptr;
}

const void* launcherData_copyDldiDriver(u32& copySize)
{
    copySize = 0;
    auto driver = (const dldi_header_t*)gLoaderHeader.dldiDriver;
    auto resident = getResident();
    if (!driver && resident)
        driver = (const dldi_header_t*)((const u8*)resident + resident->dldiOffset);
    if (!driver || driver->dldiMagic != DLDI_MAGIC || driver->driverSize < 7 || driver->driverSize > 15)
        return nullptr;
    u32 size = 1u << driver->driverSize;
    void* copy = loaderMemory_reserve(size);
    if (!copy)
        return nullptr;
    memmove(copy, driver, size);
    copySize = size;
    return copy;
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

void launcherData_copyCheats(parasite_mailbox_t* box)
{
    auto cheats = gLoaderHeader.v3.cheats;
    if (!cheats)
        return;
    if (auto list = getParasiteList())
    {
        u32 valueCheats = cheatMenuList_getValueCheatCount(list);
        u32 valueCheatsSize = valueCheats * VALUE_CHEAT_SIZE;
        auto first = (const u8*)(list + 1) + valueCheatsSize;
        u32 room = list->marker[5] - sizeof(*list) - valueCheatsSize;
        u32 size = 0;
        u32 count = 0;
        while (count < list->numberOfCheats - 1 - valueCheats && room - size >= 4)
        {
            u32 cheatLength = *(const u32*)(first + size);
            if ((cheatLength & 7) || cheatLength > room - size - 4)
                break;
            size += 4 + cheatLength;
            count++;
        }
        auto copy = count != 0 ? (pload_cheats_t*)loaderMemory_reserve(8 + size) : nullptr;
        if (copy)
        {
            copy->length = 8 + size;
            copy->numberOfCheats = count;
            memcpy(&copy->firstCheat, first, size);
            box->launcherCheats = copy;
        }
    }
    else if (!getStub() && isValidCheatList(cheats))
    {
        void* copy = loaderMemory_reserve(cheats->length);
        if (copy)
        {
            memcpy(copy, cheats, cheats->length);
            box->launcherCheats = copy;
        }
    }
}

void launcherData_copyResidentData(parasite_mailbox_t* box)
{
    if (auto resident = getResident())
    {
        box->romStartCluster = resident->romStartCluster;
        box->romSize = resident->romSize;
        box->supportsCpuBoost = resident->supportsCpuBoost;
        box->hadCheatMenu = resident->imageSectors != 0;
        gameRom_setCanMoveList(isMovedList((u32)getParasiteList()));
    }
}
