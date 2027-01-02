// Wi-Fi bridge: lets a game in DS mode use the internet connections of a DSi or 3DS, with WPA or WPA2.
//
// Games in DS mode only know the Wi-Fi hardware of the DS, which joins networks without a key or with a WEP key. The
// DSi and the 3DS have a second Wi-Fi module, for games in DSi mode. The bridge connects the two:
//   - The ARM9 of the game reads the connections of the console through the NVRAM driver of the ARM7. The bridge
//     answers with the connections for games in DSi mode (see connections.h).
//   - The ARM9 then asks the wireless manager of the ARM7 to look for networks, to join one and to send data. The
//     bridge does this with the second module instead and answers like the wireless manager (see wirelessManager.h).
//     When the game is offline again, or plays with other consoles nearby, the wireless manager does its usual work.
//   - The driver of the module (wifi.c, ath.c, sdio.c, eapol.c) comes from the projects gen4-wpa and DSWiFi. It runs
//     on its own stack for a short time in every frame (see worker.h).
//
// Both kinds of requests are words in the FIFO between the two processors. The bridge replaces the functions that
// receive them (see pxiHook.h), so it does not depend on the code of the game.
//
// All of it runs in the interrupt handlers of the ARM7 of the game, so it is never interrupted by itself.

#include "connections.h"
#include "pxiHook.h"
#include "wirelessManager.h"
#include "worker.h"
#include "wifiBridge.h"

/// @brief The bridge looks for the table once in this many frames, since not all games have one.
#define SEARCH_INTERVAL             8

/// @brief The time of the worker in every frame, in scanlines. The game plays its sound with interrupts that are about
///        82 scanlines apart.
#define WORKER_FRAME_LINES          48

/// @brief The time of the worker when the game sends a request, so that it does not have to wait for the next frame.
#define WORKER_REQUEST_LINES        16

static pxi_callback_t* sTable;
static pxi_callback_t sNvramCallback;
static pxi_callback_t sWmCallback;
static u32 sFrame;

static void receiveNvram(u32 tag, u32 data, u32 error)
{
    connections_receive(tag, data, error, sNvramCallback);
}

static void receiveWm(u32 tag, u32 data, u32 error)
{
    if (error || !wirelessManager_receive(data, sWmCallback))
        sWmCallback(tag, data, error);
    else
        worker_run(WORKER_REQUEST_LINES);
    wirelessManager_sendCallbacks();
}

/// @brief Replaces a function in the table of the game. The game can have changed it since the last frame.
static void replaceCallback(u32 tag, pxi_callback_t callback, pxi_callback_t* original)
{
    if (sTable[tag] == 0 || sTable[tag] == callback)
        return;
    *original = sTable[tag];
    sTable[tag] = callback;
}

void wifiBridge_update(void)
{
    if (sFrame == 0)
        worker_init(wirelessManager_run);
    worker_countFrame();
    connections_update();
    if (wirelessManager_isActive())
        worker_run(WORKER_FRAME_LINES);
    wirelessManager_sendCallbacks();

    const u32 handledTags = PXI_HANDLED_TAGS;
    const bool search = sFrame++ % SEARCH_INTERVAL == 0;
    if (!((handledTags >> PXI_TAG_NVRAM) & 1))
        return;
    if (!sTable || !pxiHook_isTable((u32)sTable, handledTags))
    {
        sTable = search ? pxiHook_findTable(handledTags) : 0;
        if (!sTable)
            return;
    }
    replaceCallback(PXI_TAG_NVRAM, receiveNvram, &sNvramCallback);
    replaceCallback(PXI_TAG_WM, receiveWm, &sWmCallback);
}
