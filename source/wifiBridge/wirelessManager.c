#include <string.h>
#include "connections.h"
#include "wifi.h"
#include "wifiBridge.h"
#include "wmDefinitions.h"
#include "worker.h"
#include "wirelessManager.h"

/// @brief The MAC address of the console in the memory that both processors share, for the ARM9.
#define SHARED_MAC_ADDRESS          ((u8*)0x027FFCF4)

/// @brief The offsets in the state of the wireless manager are lower by this number in SDK 3 and older.
#define OLD_STATUS_SHIFT            4

#define REQUEST_QUEUE_SIZE          16 // power of 2
#define CALLBACK_QUEUE_SIZE         32 // power of 2

/// @brief Received data is dropped if fewer callbacks than this are free, so that no other callback is lost.
#define RESERVED_CALLBACKS          8

/// @brief How many scanlines the ARM9 gets to handle a callback before the next one is sent in the next interrupt.
#define CALLBACK_WAIT_LINES         4

#define SCAN_CHANNEL_COUNT          14

typedef struct
{
    u32 data;
    pxi_callback_t original;
} request_t;

/// @brief A callback for the ARM9, with the received data if it has any.
typedef struct
{
    wm_callback_t callback;
    u32 dataSize;
    u32 signal;
    u8 destination[6];
    u8 source[6];
    u8 data[WM_DATA_MAX_SIZE];
} callback_t;

static wm_arm7_memory_t* sMemory;
static u8* sStatus;

/// @brief Whether the game started the wireless manager in a single step, like for playing with consoles nearby. The
///        library for playing online turns it on in several steps.
static bool sStartedForLocalPlay;

/// @brief Whether the Wi-Fi module of the DSi is on, or cannot be used until the game starts the wireless manager
///        again.
static bool sOnline;
static bool sFailed;

/// @brief \see OLD_STATUS_SHIFT, or 0
static u32 sStatusShift;

static request_t sRequests[REQUEST_QUEUE_SIZE];
static u32 sFirstRequest, sNextRequest;
static callback_t sCallbacks[CALLBACK_QUEUE_SIZE];
static u32 sFirstCallback, sNextCallback;

// ---- The state of the wireless manager ----

static u8* getStatus(u32 offset)
{
    return sStatus + offset - (offset >= WM_STATUS_DATA_DESTINATION ? sStatusShift : 0);
}

static u32 readStatus16(u32 offset)
{
    return *(vu16*)getStatus(offset);
}

static void writeStatus16(u32 offset, u32 value)
{
    *(vu16*)getStatus(offset) = value;
}

static u32 readStatus32(u32 offset)
{
    return *(vu32*)getStatus(offset);
}

static void writeStatus32(u32 offset, u32 value)
{
    *(vu32*)getStatus(offset) = value;
}

/// @brief Finds out which version of the SDK the state is from, by the MAC address in it. Returns false if it is not
///        known.
static bool detectStatusLayout(void)
{
    for (sStatusShift = 0; sStatusShift <= OLD_STATUS_SHIFT; sStatusShift += OLD_STATUS_SHIFT)
    {
        if (memcmp(getStatus(WM_STATUS_MAC_ADDRESS), wifiBridge_header.macAddress, 6) == 0)
            return true;
    }
    return false;
}

static bool isMainMemoryPointer(const void* pointer)
{
    return pxiHook_isMainMemory((u32)pointer) && ((u32)pointer & 3) == 0;
}

/// @brief Stores the addresses from a request that starts the wireless manager.
static bool readStartRequest(const wm_start_request_t* start)
{
    if (!isMainMemoryPointer(start->memory) || !isMainMemoryPointer(start->status))
        return false;
    sMemory = start->memory;
    sStatus = start->status;
    sStartedForLocalPlay = (start->request & 0x7FFF) == WM_INITIALIZE;
    sFailed = false;
    return true;
}

/// @brief Finds the request that started the wireless manager, if the bridge did not see it: many games only load the
///        wireless manager right before. The ARM9 uses its buffers for the requests in turn, so it is still there.
static void findStartRequest(const u8* request)
{
    for (int i = -WM_REQUEST_BUFFER_COUNT; i <= WM_REQUEST_BUFFER_COUNT; i++)
    {
        const wm_start_request_t* start = (const wm_start_request_t*)(request + i * WM_REQUEST_BUFFER_SIZE);
        const u32 number = start->request & 0xFFFF;
        if ((number == (WM_REQUEST_DONE | WM_INITIALIZE) || number == (WM_REQUEST_DONE | WM_ENABLE)) &&
            readStartRequest(start))
            return;
    }
}

// ---- Callbacks ----

static u32 getFreeCallbacks(void)
{
    return CALLBACK_QUEUE_SIZE - (sNextCallback - sFirstCallback);
}

/// @brief Returns the next callback, which is sent after \see finishCallback.
static callback_t* startCallback(u32 request, u32 result)
{
    callback_t* callback = &sCallbacks[sNextCallback % CALLBACK_QUEUE_SIZE];
    memset(&callback->callback, 0, sizeof(callback->callback));
    callback->callback.request = request;
    callback->callback.result = result;
    callback->dataSize = 0;
    return callback;
}

static void finishCallback(void)
{
    sNextCallback++;
}

static void queueResult(u32 request, u32 result)
{
    startCallback(request, result);
    finishCallback();
}

static void queueScanFailure(u32 result)
{
    startCallback(WM_START_SCAN_EX, result)->callback.scan.event = WM_EVENT_NETWORK_NOT_FOUND;
    finishCallback();
}

static void queueConnectStart(u32 result)
{
    startCallback(WM_START_CONNECT, result)->callback.connect.event = WM_EVENT_CONNECT_START;
    finishCallback();
}

static void queueConnectEvent(u32 event, u32 reason, const u8* bssid)
{
    wm_callback_t* callback = &startCallback(WM_START_CONNECT, WM_RESULT_SUCCESS)->callback;
    callback->connect.event = event;
    callback->connect.console = readStatus16(WM_STATUS_CONSOLE_NUMBER);
    callback->connect.reason = reason;
    memcpy(callback->connect.bssid, bssid, 6);
    callback->connect.parentSize = readStatus16(WM_STATUS_PARENT_SIZE);
    callback->connect.childSize = readStatus16(WM_STATUS_CHILD_SIZE);
    finishCallback();
}

static u32 getLinkLevel(u32 signal)
{
    return signal >= 20 ? 3 : (signal >= 14 ? 2 : (signal >= 8 ? 1 : 0));
}

/// @brief Returns the signal strength in the format of the wireless manager. The low bits are the speed of 2 Mbit/s.
static u32 encodeSignal(u32 signal)
{
    return ((signal > 63 ? 63 : signal) << 2) | 2;
}

/// @brief Copies received data to the memory of the game, which has two buffers for it. Returns false if the game does
///        not want any data now.
static bool storeData(callback_t* callback)
{
    if (!readStatus32(WM_STATUS_DATA_ACTIVE) || readStatus16(WM_STATUS_STATE) != WM_STATE_DATA ||
        sizeof(wm_data_t) + callback->dataSize > readStatus16(WM_STATUS_BUFFER_SIZE))
        return false;
    const u32 index = (readStatus16(WM_STATUS_BUFFER_INDEX) ^ 1) & 1;
    writeStatus16(WM_STATUS_BUFFER_INDEX, index);
    wm_data_t* data = (wm_data_t*)readStatus32(WM_STATUS_BUFFERS + 4 * index);
    if (!data)
        return false;
    memset(data, 0, sizeof(*data));
    data->length = callback->dataSize;
    data->rateAndSignal = encodeSignal(callback->signal);
    memcpy(data->destination, callback->destination, 6);
    memcpy(data->source, callback->source, 6);
    memcpy(data + 1, callback->data, callback->dataSize);
    callback->callback.receive.data = data;
    return true;
}

/// @brief Waits a short time until the ARM9 has handled the last callback. Returns false if it takes longer.
static bool waitForArm9(void)
{
    u32 lines = 0;
    u32 lastLine = REG_VCOUNT;
    while ((WM_CALLBACK_CONTROL & WM_CALLBACK_BUSY) || (REG_FIFO_CNT & FIFO_CNT_SEND_FULL))
    {
        const u32 line = REG_VCOUNT;
        if (line == lastLine)
            continue;
        lastLine = line;
        if (++lines > CALLBACK_WAIT_LINES)
            return false;
    }
    return true;
}

void wirelessManager_sendCallbacks(void)
{
    while (sFirstCallback != sNextCallback && waitForArm9())
    {
        callback_t* callback = &sCallbacks[sFirstCallback++ % CALLBACK_QUEUE_SIZE];
        if (callback->dataSize != 0 && !storeData(callback))
            continue;
        WM_CALLBACK_CONTROL |= WM_CALLBACK_BUSY;
        memcpy(sMemory->callbackBuffer, &callback->callback, sizeof(callback->callback));
        pxiHook_send(PXI_TAG_WM, (u32)sMemory->callbackBuffer);
    }
}

void wifi_onReceive(const u8* destination, const u8* source, const u8* data, u32 size, u32 signal)
{
    if (size == 0 || size > WM_DATA_MAX_SIZE || getFreeCallbacks() <= RESERVED_CALLBACKS ||
        memcmp(source, wifi_getMacAddress(), 6) == 0)
        return;
    callback_t* callback = startCallback(WM_START_DATA, WM_RESULT_SUCCESS);
    callback->callback.receive.event = WM_EVENT_DATA_RECEIVED;
    callback->dataSize = size;
    callback->signal = signal;
    memcpy(callback->destination, destination, 6);
    memcpy(callback->source, source, 6);
    memcpy(callback->data, data, size);
    finishCallback();
}

/// @brief Clears the state of a connection.
static void clearConnection(u32 state)
{
    writeStatus16(WM_STATUS_CONSOLES, 0);
    writeStatus16(WM_STATUS_READY_CONSOLES, 0);
    writeStatus32(WM_STATUS_SHARING_ACTIVE, 0);
    writeStatus32(WM_STATUS_DATA_ACTIVE, 0);
    writeStatus32(WM_STATUS_VSYNC_ACTIVE, 0);
    writeStatus32(WM_STATUS_WEP_ACTIVE, 0);
    writeStatus16(WM_STATUS_WEP_MODE, 0);
    memset(getStatus(WM_STATUS_WEP_KEYS), 0, WM_STATUS_WEP_KEYS_SIZE);
    writeStatus16(WM_STATUS_BEACON_EVENTS, 0);
    writeStatus16(WM_STATUS_STATE, state);
}

void wifi_onConnectionLost(u32 reason)
{
    if (readStatus16(WM_STATUS_CONSOLES) == 0)
        return;
    u8 bssid[6];
    memcpy(bssid, getStatus(WM_STATUS_BSSID), 6);
    clearConnection(WM_STATE_CLASS1);
    queueConnectEvent(WM_EVENT_DISCONNECTED, reason, bssid);
}

// ---- Requests ----

static void setMacAddress(const u8* address)
{
    memcpy(getStatus(WM_STATUS_MAC_ADDRESS), address, 6);
    memcpy(SHARED_MAC_ADDRESS, address, 6);
}

/// @brief Turns the Wi-Fi module of the DSi on. Returns false if it does not work.
static bool goOnline(void)
{
    if (sOnline)
        return true;
    if (sFailed || !sStatus)
        return false;
    if (!detectStatusLayout() || !wifi_start())
    {
        sFailed = true;
        return false;
    }
    // The game sends its own address to the network, which only accepts that of the module.
    setMacAddress(wifi_getMacAddress());
    sOnline = true;
    return true;
}

/// @brief Turns the Wi-Fi module of the DSi off, so that the game can use that of the DS again.
static void goOffline(void)
{
    if (!sOnline)
        return;
    wifi_stop();
    setMacAddress(wifiBridge_header.macAddress);
    sOnline = false;
}

static void writeNetwork(wm_network_t* network, const wifi_bss* bss)
{
    memset(network, 0, sizeof(*network));
    network->length = sizeof(*network) / 2;
    network->signal = encodeSignal(bss->snr);
    memcpy(network->bssid, bss->bssid, 6);
    network->ssidLength = bss->ssid_len;
    memcpy(network->ssid, bss->ssid, bss->ssid_len);
    network->capabilities = bss->capability;
    // The game sees its connections with WPA as connections without a key, so the network must not have one either.
    const wifi_bridge_connection_t* connection = connections_find(bss->ssid, bss->ssid_len);
    if (bss->proto != 0 && connection && connection->security >= WIFI_SECURITY_WPA_TKIP)
        network->capabilities &= ~WM_CAPABILITY_PRIVACY;
    network->basicRates = 0x0003;
    network->supportedRates = 0x0003;
    network->beaconPeriod = bss->beacon_period ? bss->beacon_period : 100;
    network->dtimPeriod = bss->dtim_period ? bss->dtim_period : 1;
    network->channel = bss->channel;
}

/// @brief Returns whether the game is looking for this network.
static bool matchesScan(const wm_scan_request_t* scan, u32 channels, const wifi_bss* bss)
{
    static const u8 sAnyBssid[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
    u32 length = scan->type >= WM_SCAN_TYPE_MATCH_START && scan->ssidMatchLength < scan->ssidLength ?
        scan->ssidMatchLength : scan->ssidLength;
    if (length > WIFI_CONNECTION_SSID_SIZE)
        length = WIFI_CONNECTION_SSID_SIZE;
    return wifi_isNewResult(bss) && ((channels >> (bss->channel - 1)) & 1) &&
        (memcmp(scan->bssid, sAnyBssid, 6) == 0 || memcmp(scan->bssid, bss->bssid, 6) == 0) &&
        bss->ssid_len >= length && memcmp(scan->ssid, bss->ssid, length) == 0;
}

static void startScan(const wm_scan_request_t* scan)
{
    const u32 state = readStatus16(WM_STATUS_STATE);
    if (state != WM_STATE_IDLE && state != WM_STATE_CLASS1 && state != WM_STATE_SCAN)
    {
        queueScanFailure(WM_RESULT_ILLEGAL_STATE);
        return;
    }
    const u32 channels = scan->channels & (readStatus16(WM_STATUS_CHANNELS) >> 1);
    if (channels == 0 || !isMainMemoryPointer(scan->buffer) || scan->bufferSize < sizeof(wm_network_t))
    {
        queueScanFailure(WM_RESULT_INVALID_PARAMETER);
        return;
    }
    writeStatus32(WM_STATUS_SCAN_BUFFER, (u32)scan->buffer);
    writeStatus16(WM_STATUS_SCAN_CHANNELS, scan->channels);
    writeStatus16(WM_STATUS_STATE, WM_STATE_SCAN);

    u32 ssidLength = scan->ssidLength > WIFI_CONNECTION_SSID_SIZE ? WIFI_CONNECTION_SSID_SIZE : scan->ssidLength;
    wifi_startResults();
    for (u32 i = 1; i <= SCAN_CHANNEL_COUNT; i++)
    {
        if ((channels >> (i - 1)) & 1)
            wifi_scanChannel(i, scan->ssid, ssidLength, scan->channelTime);
    }

    memset(scan->buffer, 0, scan->bufferSize);
    wm_callback_t* callback = &startCallback(WM_START_SCAN_EX, WM_RESULT_SUCCESS)->callback;
    const wifi_bss* results;
    const u32 resultCount = wifi_getResults(&results);
    u32 maximum = scan->bufferSize / sizeof(wm_network_t);
    if (maximum > WM_MAX_NETWORKS)
        maximum = WM_MAX_NETWORKS;
    u32 count = 0;
    for (u32 i = 0; i < resultCount && count < maximum; i++)
    {
        if (!matchesScan(scan, channels, &results[i]))
            continue;
        writeNetwork(&scan->buffer[count], &results[i]);
        callback->scan.networks[count] = &scan->buffer[count];
        callback->scan.linkLevels[count] = getLinkLevel(results[i].snr);
        count++;
    }
    callback->scan.event = count != 0 ? WM_EVENT_NETWORK_FOUND : WM_EVENT_NETWORK_NOT_FOUND;
    callback->scan.channels = channels;
    callback->scan.count = count;
    finishCallback();
}

static void endScan(void)
{
    if (readStatus16(WM_STATUS_STATE) != WM_STATE_SCAN)
    {
        queueResult(WM_END_SCAN, WM_RESULT_ILLEGAL_STATE);
        return;
    }
    writeStatus16(WM_STATUS_STATE, WM_STATE_IDLE);
    queueResult(WM_END_SCAN, WM_RESULT_SUCCESS);
}

/// @brief Gets the network to join: the one that the module found, or only what the game knows about it.
static wifi_bss getNetwork(const wm_network_t* network)
{
    const wifi_bss* found = wifi_findResult(network->bssid);
    if (found)
        return *found;
    wifi_bss bss;
    memset(&bss, 0, sizeof(bss));
    memcpy(bss.bssid, network->bssid, 6);
    bss.ssid_len = network->ssidLength > sizeof(bss.ssid) ? sizeof(bss.ssid) : network->ssidLength;
    memcpy(bss.ssid, network->ssid, bss.ssid_len);
    bss.channel = network->channel;
    bss.capability = network->capabilities;
    return bss;
}

static void startConnect(const wm_connect_request_t* connect)
{
    if (readStatus16(WM_STATUS_STATE) != WM_STATE_IDLE)
    {
        queueConnectStart(WM_RESULT_ILLEGAL_STATE);
        return;
    }
    memcpy(sMemory->network, connect->network, sizeof(sMemory->network));
    queueConnectStart(WM_RESULT_SUCCESS);

    const wifi_bss bss = getNetwork(connect->network);
    const wifi_bridge_connection_t* connection = connections_find(bss.ssid, bss.ssid_len);
    wifi_bridge_connection_t gameConnection;
    if ((!connection || connection->security == WIFI_SECURITY_OPEN) && readStatus32(WM_STATUS_WEP_ACTIVE))
    {
        // The user has set up the connection in the game.
        memset(&gameConnection, 0, sizeof(gameConnection));
        gameConnection.security = WIFI_SECURITY_WEP;
        gameConnection.wepMode = readStatus16(WM_STATUS_WEP_MODE);
        memcpy(gameConnection.wepKey, getStatus(WM_STATUS_WEP_KEYS), sizeof(gameConnection.wepKey));
        connection = &gameConnection;
    }
    if (!wifi_connect(&bss, connection, connect->authentication == 1))
    {
        queueResult(WM_START_CONNECT, WM_RESULT_FAILED);
        return;
    }
    writeStatus16(WM_STATUS_CONSOLE_NUMBER, 1);
    memcpy(getStatus(WM_STATUS_BSSID), bss.bssid, 6);
    writeStatus16(WM_STATUS_GROUP_ID, 0);
    writeStatus16(WM_STATUS_LINK_LEVEL, getLinkLevel(bss.snr));
    writeStatus16(WM_STATUS_CONSOLES, 1);
    writeStatus16(WM_STATUS_READY_CONSOLES, 1);
    writeStatus16(WM_STATUS_STATE, WM_STATE_CONNECTED);
    writeStatus16(WM_STATUS_BEACON_EVENTS, 1);
    queueConnectEvent(WM_EVENT_CONNECTED, 0, bss.bssid);
}

static void disconnect(const wm_disconnect_request_t* request)
{
    const u32 state = readStatus16(WM_STATUS_STATE);
    const bool connected = (state == WM_STATE_CONNECTED || state == WM_STATE_DATA) &&
        readStatus16(WM_STATUS_CONSOLES) != 0;
    if (connected)
    {
        u8 bssid[6];
        memcpy(bssid, getStatus(WM_STATUS_BSSID), 6);
        wifi_disconnect();
        clearConnection(WM_STATE_IDLE);
        queueConnectEvent(WM_EVENT_DISCONNECTED_BY_GAME, 0, bssid);
    }
    wm_callback_t* callback = &startCallback(WM_DISCONNECT, connected ? WM_RESULT_SUCCESS :
        WM_RESULT_ILLEGAL_STATE)->callback;
    callback->disconnect.consoles = request->consoles;
    callback->disconnect.disconnectedConsoles = connected ? 1 : 0;
    finishCallback();
}

static void sendData(const wm_send_request_t* request)
{
    memcpy(getStatus(WM_STATUS_DATA_DESTINATION), request->destination, 6);
    const bool sent = request->size == 0 || wifi_send(request->destination, request->data, request->size);
    queueResult(WM_SEND_DATA, sent ? WM_RESULT_SUCCESS : WM_RESULT_FAILED);
}

static void endData(void)
{
    if (readStatus16(WM_STATUS_STATE) != WM_STATE_DATA)
    {
        queueResult(WM_END_DATA, WM_RESULT_ILLEGAL_STATE);
        return;
    }
    writeStatus32(WM_STATUS_DATA_ACTIVE, 0);
    writeStatus16(WM_STATUS_STATE, WM_STATE_CONNECTED);
    queueResult(WM_END_DATA, WM_RESULT_SUCCESS);
}

/// @brief Returns whether a scan is for networks and not for other consoles.
static bool isInternetScan(void)
{
    return !sStartedForLocalPlay || connections_wereRead();
}

/// @brief Handles a request to join a network. Returns false if it is for the original wireless manager.
static bool handleConnect(const wm_connect_request_t* connect)
{
    const wm_network_t* network = connect->network;
    // After an attempt that failed, the game resets the wireless manager and joins the network without a new scan.
    if (!sStatus || !isMainMemoryPointer(network) || network->gameInfoLength != 0)
        return false;
    const wifi_bridge_connection_t* connection = connections_find(network->ssid, network->ssidLength);
    const bool usesWpa = connection && connection->security >= WIFI_SECURITY_WPA_TKIP;
    // The original wireless manager would join any network with the name of a connection with WPA without a key.
    if (!sOnline && !usesWpa && !wifi_findResult(network->bssid))
        return false;
    if (goOnline())
        startConnect(connect);
    else
        queueConnectStart(WM_RESULT_FAILED);
    return true;
}

/// @brief Handles a request with the Wi-Fi module of the DSi. Returns false if it is for the original wireless manager.
static bool handleRequest(const void* request)
{
    const u32 number = *(const vu16*)request;
    switch (number)
    {
        case WM_RESET:
        case WM_END:
        case WM_DISABLE:
        case WM_POWER_OFF:
            goOffline();
            return false;
        case WM_START_SCAN_EX:
            if (!sStatus)
                findStartRequest((const u8*)request);
            if (!isInternetScan() || !goOnline())
                return false;
            startScan((const wm_scan_request_t*)request);
            return true;
        case WM_START_CONNECT:
            return handleConnect((const wm_connect_request_t*)request);
    }
    if (!sOnline)
        return false;
    switch (number)
    {
        case WM_END_SCAN:       endScan(); return true;
        case WM_DISCONNECT:     disconnect((const wm_disconnect_request_t*)request); return true;
        case WM_SEND_DATA:      sendData((const wm_send_request_t*)request); return true;
        case WM_END_DATA:       endData(); return true;
        default:                return false;
    }
}

bool wifi_isCanceled(void)
{
    // The first request is the one that is being handled.
    for (u32 i = sFirstRequest + 1; i != sNextRequest; i++)
    {
        const u32 number = *(const vu16*)sRequests[i % REQUEST_QUEUE_SIZE].data;
        if (number == WM_RESET || number == WM_END || number == WM_DISABLE || number == WM_POWER_OFF ||
            number == WM_DISCONNECT)
            return true;
    }
    return false;
}

bool wirelessManager_isActive(void)
{
    return sOnline || sFirstRequest != sNextRequest;
}

bool wirelessManager_receive(u32 data, pxi_callback_t original)
{
    if (!isMainMemoryPointer((const void*)data))
        return false;
    const u32 number = *(const vu16*)data;
    if (number == WM_INITIALIZE || number == WM_ENABLE)
        readStartRequest((const wm_start_request_t*)data);
    // All requests stay in their order. While the bridge has nothing to do, only the first ones of a connection go to
    // the worker.
    if ((!wirelessManager_isActive() && number != WM_START_SCAN_EX && number != WM_START_CONNECT) ||
        sNextRequest - sFirstRequest == REQUEST_QUEUE_SIZE)
        return false;
    sRequests[sNextRequest++ % REQUEST_QUEUE_SIZE] = (request_t) { data, original };
    return true;
}

void wirelessManager_run(void)
{
    while (true)
    {
        if (sFirstRequest != sNextRequest)
        {
            const request_t* request = &sRequests[sFirstRequest % REQUEST_QUEUE_SIZE];
            if (handleRequest((const void*)request->data))
                *(vu16*)request->data |= WM_REQUEST_DONE;
            else
                request->original(PXI_TAG_WM, request->data, 0);
            sFirstRequest++;
            worker_check();
            continue;
        }
        if (sOnline)
        {
            wifi_poll();
            if (wifi_isConnected())
                writeStatus16(WM_STATUS_LINK_LEVEL, getLinkLevel(wifi_getSignal()));
        }
        worker_yield();
    }
}
