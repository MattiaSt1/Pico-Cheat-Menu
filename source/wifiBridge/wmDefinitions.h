#pragma once
#include <nds/ndstypes.h>

// The data that the wireless manager (WM) of the SDK exchanges between the ARM9 and the ARM7 of a game: the requests of
// the ARM9, the callbacks of the ARM7 and the state that both of them read. The layouts were taken from gen4-wpa and
// kart-wpa by John Adler (arm7/src/game.h, Apache License 2.0, see licenses/apache-2.0.txt) and changed into
// structures.

/// @brief The word that the ARM7 sends sets this bit until the ARM9 has handled the callback.
#define WM_CALLBACK_CONTROL         (*(vu16*)0x027FFF96)
#define WM_CALLBACK_BUSY            (1 << 0)

/// @brief The ARM7 sets this bit in the number of a request once it has handled it.
#define WM_REQUEST_DONE             0x8000

/// @brief The size of the buffers for the requests, which follow each other in the memory of the ARM9, and their
///        number.
#define WM_REQUEST_BUFFER_SIZE      0x100
#define WM_REQUEST_BUFFER_COUNT     10

/// @brief The numbers of the requests, which the callbacks have too.
enum
{
    WM_INITIALIZE = 0,
    WM_RESET = 1,
    WM_END = 2,
    WM_ENABLE = 3,
    WM_DISABLE = 4,
    WM_POWER_OFF = 6,
    WM_END_SCAN = 11,
    WM_START_CONNECT = 12,
    WM_DISCONNECT = 13,
    WM_START_DATA = 17,         // StartDCF
    WM_SEND_DATA = 18,          // SetDCFData
    WM_END_DATA = 19,           // EndDCF
    WM_START_SCAN_EX = 38
};

/// @brief The result in a callback.
enum
{
    WM_RESULT_SUCCESS = 0,
    WM_RESULT_FAILED = 1,
    WM_RESULT_ILLEGAL_STATE = 3,
    WM_RESULT_INVALID_PARAMETER = 6
};

/// @brief What happened, in a callback.
enum
{
    WM_EVENT_NETWORK_NOT_FOUND = 4,
    WM_EVENT_NETWORK_FOUND = 5,
    WM_EVENT_CONNECT_START = 6,
    WM_EVENT_CONNECTED = 7,
    WM_EVENT_DISCONNECTED = 9,
    WM_EVENT_DATA_RECEIVED = 15,
    WM_EVENT_DISCONNECTED_BY_GAME = 26
};

/// @brief The state of the wireless manager.
enum
{
    WM_STATE_IDLE = 2,
    WM_STATE_CLASS1 = 3,
    WM_STATE_SCAN = 5,
    WM_STATE_CONNECTED = 8,
    WM_STATE_DATA = 11
};

/// @brief The memory that the wireless manager of the ARM7 got from the ARM9 (WMArm7Buf).
typedef struct
{
    u32 status;
    u32 reserved0;
    u8* callbackBuffer;
    u32 reserved1;
    u8 network[192];            // the network of the last connection, a wm_network_t with more data
} wm_arm7_memory_t;

/// @brief WM_INITIALIZE and WM_ENABLE.
typedef struct
{
    u32 request;
    wm_arm7_memory_t* memory;
    u8* status;
} wm_start_request_t;

/// @brief A network (WMBssDesc).
typedef struct
{
    u16 length;                 // in halfwords
    u16 signal;
    u8 bssid[6];
    u16 ssidLength;
    u8 ssid[32];
    u16 capabilities;
    u16 basicRates;
    u16 supportedRates;
    u16 beaconPeriod;
    u16 dtimPeriod;
    u16 channel;
    u16 cfpPeriod;
    u16 cfpDuration;
    u16 gameInfoLength;         // 0 unless it is another console
    u16 elementCount;
} wm_network_t;

#define WM_CAPABILITY_PRIVACY       (1 << 4)

/// @brief WM_START_SCAN_EX
typedef struct
{
    u16 request;
    u16 channels;               // one bit for each channel, bit 0 is channel 1
    wm_network_t* buffer;
    u16 bufferSize;
    u16 channelTime;            // in milliseconds
    u8 bssid[6];                // all FF for any
    u16 type;
    u16 ssidLength;
    u8 ssid[32];
    u16 ssidMatchLength;
} wm_scan_request_t;

/// @brief The first type of a scan that compares only the start of the name (\see wm_scan_request_t::ssidMatchLength).
#define WM_SCAN_TYPE_MATCH_START    2

/// @brief WM_START_CONNECT
typedef struct
{
    u32 request;
    const wm_network_t* network;
    u8 ssid[24];
    u32 powerSave;
    u16 reserved;
    u16 authentication;         // 1 = shared key
} wm_connect_request_t;

/// @brief WM_DISCONNECT
typedef struct
{
    u32 request;
    u32 consoles;               // one bit for each console
} wm_disconnect_request_t;

/// @brief WM_SEND_DATA
typedef struct
{
    u32 request;
    u8 destination[6];
    u16 reserved;
    const u8* data;
    u32 size;
} wm_send_request_t;

/// @brief The data that a game received (WMDcfRecvBuf). The data follows it.
typedef struct
{
    u16 frameId;
    u16 reserved0[2];
    u16 length;
    u16 reserved1[3];
    u16 rateAndSignal;
    u16 reserved2[4];
    u8 destination[6];
    u8 source[6];
    u16 reserved3[4];
} wm_data_t;

#define WM_DATA_MAX_SIZE            1508

#define WM_MAX_NETWORKS             16

/// @brief A callback for the ARM9. Everything after the result depends on the request.
typedef struct
{
    u16 request;
    u16 result;
    union
    {
        struct
        {
            u16 reserved[2];
            u16 event;
            u16 channels;
            u16 reserved1;
            u16 count;
            wm_network_t* networks[WM_MAX_NETWORKS];
            u16 linkLevels[WM_MAX_NETWORKS];
        } scan;
        struct
        {
            u16 reserved[2];
            u16 event;
            u16 console;
            u16 reason;
            u16 reserved1;
            u8 bssid[6];
            u16 parentSize;
            u16 childSize;
        } connect;
        struct
        {
            u16 reserved[2];
            u16 consoles;
            u16 disconnectedConsoles;
        } disconnect;
        struct
        {
            u16 event;
            u16 reserved;
            wm_data_t* data;
        } receive;
        u8 bytes[124];
    };
} wm_callback_t;

_Static_assert(sizeof(wm_network_t) == 0x40, "Unexpected layout");
_Static_assert(__builtin_offsetof(wm_scan_request_t, ssidMatchLength) == 0x36, "Unexpected layout");
_Static_assert(__builtin_offsetof(wm_connect_request_t, authentication) == 0x26, "Unexpected layout");
_Static_assert(__builtin_offsetof(wm_send_request_t, data) == 12, "Unexpected layout");
_Static_assert(__builtin_offsetof(wm_data_t, destination) == 0x18 && sizeof(wm_data_t) == 0x2C, "Unexpected layout");
_Static_assert(sizeof(wm_callback_t) == 0x80, "Unexpected layout");
_Static_assert(__builtin_offsetof(wm_callback_t, scan.networks) == 16, "Unexpected layout");
_Static_assert(__builtin_offsetof(wm_callback_t, scan.linkLevels) == 80, "Unexpected layout");
_Static_assert(__builtin_offsetof(wm_callback_t, connect.bssid) == 16, "Unexpected layout");

// Offsets in the state of the wireless manager (WMStatus). Those from WM_STATUS_DATA_DESTINATION on are 4 bytes lower
// in SDK 3 and older.
#define WM_STATUS_STATE             0x000 // u16
#define WM_STATUS_DATA_ACTIVE       0x010 // u32
#define WM_STATUS_SHARING_ACTIVE    0x014 // u32
#define WM_STATUS_VSYNC_ACTIVE      0x01C // u32
#define WM_STATUS_PARENT_SIZE       0x030 // u16
#define WM_STATUS_CHILD_SIZE        0x032 // u16
#define WM_STATUS_READY_CONSOLES    0x086 // u16
#define WM_STATUS_DATA_DESTINATION  0x0A2 // u8[6]
#define WM_STATUS_BUFFER_INDEX      0x0AE // u16
#define WM_STATUS_BUFFERS           0x0B0 // wm_data_t*[2]
#define WM_STATUS_BUFFER_SIZE       0x0B8 // u16
#define WM_STATUS_GROUP_ID          0x0BA // u16
#define WM_STATUS_LINK_LEVEL        0x0BC // u16
#define WM_STATUS_BEACON_EVENTS     0x0C2 // u16
#define WM_STATUS_MAC_ADDRESS       0x0E0 // u8[6]
#define WM_STATUS_CONSOLES          0x182 // u16
#define WM_STATUS_SCAN_BUFFER       0x184 // u32
#define WM_STATUS_CONSOLE_NUMBER    0x188 // u16
#define WM_STATUS_BSSID             0x18A // u8[6]
#define WM_STATUS_SCAN_CHANNELS     0x190 // u16
#define WM_STATUS_WEP_MODE          0x196 // u16
#define WM_STATUS_WEP_ACTIVE        0x198 // u32
#define WM_STATUS_WEP_KEYS          0x19C // u8[80]
#define WM_STATUS_WEP_KEYS_SIZE     80
#define WM_STATUS_CHANNELS          0x1F4 // u16, one bit for each channel, bit 1 is channel 1
