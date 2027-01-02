#include "common.h"
#include <initializer_list>
#include <string.h>
#include "CheatPreprocessor.h"
#include "GameRom.h"
#include "LoaderMemory.h"
#include "WifiBridge.h"
#include "WifiBridgeDefinitions.h"
#include "WifiSettings.h"
#include "ParasiteDefinitions.h"
#include "dldiHeader.h"
#include "resident_bin.h"
#include "CheatList.h"

/// @brief Returns the room for enabled cheats in the cheat list for a game in DSi mode, where the list must end before
///        the memory that the ARM9 and the ARM7 share. That memory starts 12 KB earlier than in DS mode, so a list with
///        the full room can be too long.
/// @param listAddress The address of the list (\see gameRom_findDsiModeListAddress).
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

cheat_menu_list_header_t* cheatList_build(const parasite_mailbox_t* box, u32 activeCheatsSize, u32 imageSize,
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
    u32 dldiOffset = loaderMemory_align32(blob->totalSize);
    u32 residentSize = dldiOffset + loaderMemory_align32(driverSize);
    if (box->wifiConnectionCount != 0)
        residentSize += loaderMemory_align32(wifiSettings_getDnsHookSize());
    if (dsiModeAddress != 0)
    {
        u32 minimumSize = (launcherCheats ? launcherCheats->length - 8 : 0) + PARASITE_MIN_FREE_CHEATS_SIZE +
            (CHEAT_SEARCH_MAX_LOCKS + MY_CHEATS_MAX) * VALUE_CHEAT_SIZE;
        if (minimumSize > activeCheatsSize)
            minimumSize = activeCheatsSize;
        activeCheatsSize = limitActiveCheatsSize(dsiModeAddress, sizeof(cheat_menu_list_header_t) + residentSize,
            activeCheatsSize, minimumSize);
    }
    u32 residentOffset = loaderMemory_align32(sizeof(cheat_menu_list_header_t) + activeCheatsSize);
    u32 length = residentOffset + residentSize;
    auto list = (cheat_menu_list_header_t*)loaderMemory_reserve(length);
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
    list->language[0] = CHEAT_MENU_MARKER_OPCODE;
    list->arm7Call[0] = CHEAT_MENU_RUN_CODE_OPCODE;
    list->arm7Call[1] = 8;
    list->arm7Call[2] = CHEAT_MENU_ARM7_CALL_RETURN;
    list->wifiCall[0] = CHEAT_MENU_MARKER_OPCODE;
    list->wifiCall[2] = CHEAT_MENU_MARKER_OPCODE;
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
    header->romStartCluster = box->romStartCluster;
    header->romSize = box->romSize;
    header->supportsCpuBoost = box->supportsCpuBoost;
    header->dsiGame = box->supportsCpuBoost && gameRom_supportsDsiMode(box);
    memcpy(resident + dldiOffset, driver, driverSize);
    return list;
}

void cheatList_addMyCheats(cheat_menu_list_header_t* list, const my_cheats_t* myCheats)
{
    auto resident = (cheat_menu_resident_t*)((u8*)list + list->marker[5]);
    u32 enabledCount = 0;
    for (u32 i = 0; i < myCheats->count; i++)
        enabledCount += (myCheats->cheats[i].flags & MY_CHEAT_ENABLED) != 0;
    u32 size = enabledCount * VALUE_CHEAT_SIZE;
    u32 usedSize = 0;
    for (u32 i = 1; i < list->numberOfCheats; i++)
        usedSize += 4 + *(const u32*)((const u8*)(list + 1) + usedSize);
    if (size == 0 || usedSize + size > list->marker[5] - sizeof(*list))
        return;
    auto destination = (u8*)(list + 1);
    memmove(destination + size, destination, usedSize);
    for (u32 i = 0; i < myCheats->count; i++)
    {
        const auto& cheat = myCheats->cheats[i];
        if (!(cheat.flags & MY_CHEAT_ENABLED))
            continue;
        valueCheat_write((u32*)destination, cheat.address, cheat.value, cheat.size);
        destination += VALUE_CHEAT_SIZE;
    }
    list->numberOfCheats += enabledCount;
    resident->myCheatCount = enabledCount;
}

cheat_menu_list_header_t* cheatList_buildForSettings(const parasite_mailbox_t* box)
{
    auto launcherCheats = (const pload_cheats_t*)box->launcherCheats;
    return cheatList_build(box, launcherCheats ? launcherCheats->length - 8 : 0, 0, 0);
}

bool cheatList_isNeededForSettings(const parasite_mailbox_t* box)
{
    return box->settings[SETTING_LANGUAGE] != GAME_LANGUAGE_CONSOLE ||
        box->settings[SETTING_SOFT_RESET] != SOFT_RESET_TO_GAME ||
        (box->settings[SETTING_DNS] != DNS_SERVER_CONSOLE && box->wifiConnectionCount != 0) ||
        parasite_wantsWifiBridge(box);
}

void cheatList_storeSettings(const parasite_mailbox_t* box)
{
    auto list = (cheat_menu_list_header_t*)box->cheatList;
    if (!list)
        return;
    u32 slots[SETTING_SLOT_COUNT];
    for (u32 i = 0; i < SETTING_SLOT_COUNT; i++)
        slots[i] = box->settingSlots[i];
    auto resident = (cheat_menu_resident_t*)((u8*)list + list->marker[5]);
    resident->settings = 0;
    for (u32 i = 0; i < SETTING_ROW_COUNT; i++)
        resident->settings |= gameSettings_pack(slots, i);
    resident->customDns = box->settings[SETTING_CUSTOM_DNS];
}

void cheatList_setLanguage(const parasite_mailbox_t* box)
{
    const u32 language = box->settings[SETTING_LANGUAGE];
    auto list = (cheat_menu_list_header_t*)box->cheatList;
    if (!list || language == GAME_LANGUAGE_CONSOLE)
        return;
    list->language[0] = CHEAT_MENU_LANGUAGE_OPCODE;
    list->language[1] = language - GAME_LANGUAGE_JAPANESE;
}

void cheatList_prepareMove(parasite_mailbox_t* box, const nds_header_ntr_t* romHeader)
{
    static cheat_menu_list_stub_t* sStub;
    box->listStub = nullptr;
    if (!box->cheatList || !box->consoleInDsiMode || !gameRom_supportsDsiMode(box) ||
        box->cheatList->length > PARASITE_MOVED_LIST_MAX_SIZE || !gameRom_canMoveList(romHeader))
        return;
    if (!sStub)
    {
        sStub = (cheat_menu_list_stub_t*)loaderMemory_reserve(sizeof(*sStub));
        if (!sStub)
            return;
        static const u32 sCode[] = CHEAT_MENU_STUB_CODE;
        static_assert(sizeof(sCode) == sizeof(sStub->code));
        const u32 codeSize = sizeof(sStub->code) + sizeof(sStub->list);
        memset(sStub, 0, sizeof(*sStub));
        sStub->length = sizeof(*sStub);
        sStub->numberOfCheats = 1;
        sStub->cheatLength = sizeof(sStub->marker) + sizeof(sStub->runCode) + codeSize;
        sStub->marker[0] = CHEAT_MENU_MARKER_OPCODE;
        sStub->marker[1] = CHEAT_MENU_LIST_MAGIC0;
        sStub->marker[2] = CHEAT_MENU_MARKER_OPCODE;
        sStub->marker[3] = CHEAT_MENU_STUB_MAGIC1;
        sStub->runCode[0] = CHEAT_MENU_RUN_CODE_OPCODE;
        sStub->runCode[1] = codeSize;
        memcpy(sStub->code, sCode, sizeof(sCode));
    }
    box->listStub = sStub;
}

void cheatList_preprocess(const parasite_mailbox_t* box)
{
    if (!box->listStub || !box->cheatList)
        return;
    auto cheat = (pload_cheat_t*)&box->cheatList->markerLength;
    for (u32 i = 0; i < box->cheatList->numberOfCheats; i++)
    {
        CheatPreprocessor().PreprocessCheat(cheat);
        cheat = (pload_cheat_t*)((u8*)cheat + 4 + cheat->length);
    }
}

/// @brief Writes the part of the marker cheat that runs the DNS hook, which must be after it, or the Wi-Fi bridge.
/// @param jump The instruction that jumps to it, and its second word if it has one.
static void setWifiCall(cheat_menu_list_header_t* list, u32 jump, u32 jumpAddress)
{
    list->wifiCall[0] = CHEAT_MENU_RUN_CODE_OPCODE;
    list->wifiCall[1] = 8;
    list->wifiCall[2] = jump;
    list->wifiCall[3] = jumpAddress;
}

void cheatList_installWifi(const parasite_mailbox_t* box)
{
    auto list = (cheat_menu_list_header_t*)box->cheatList;
    if (!list)
        return;
    const bool useDns = box->settings[SETTING_DNS] != DNS_SERVER_CONSOLE;
    const u32 dns = dnsServer_getAddress(box->settings[SETTING_DNS], box->settings[SETTING_CUSTOM_DNS]);
    const u32 hookSize = box->wifiConnectionCount != 0 ? loaderMemory_align32(wifiSettings_getDnsHookSize()) : 0;
    if (hookSize != 0 && useDns && !box->useWifiBridge)
    {
        u8* hook = (u8*)list + list->length - hookSize;
        wifiSettings_writeDnsHook(hook, dns, gameRom_supportsDsiMode(box));
        const u32 distance = hook - (const u8*)&list->wifiCall[2] - 8;
        setWifiCall(list, 0xEA000000 | (distance >> 2), 0); // b hook
        return;
    }
    list->length -= hookSize;
    list->marker[7] -= hookSize;
    if (box->useWifiBridge)
    {
        wifiBridge_install(useDns, dns);
        setWifiCall(list, 0xE51FF004, WIFI_BRIDGE_ADDRESS); // ldr pc, [pc, #-4]
    }
}
