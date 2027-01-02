// SPDX-License-Identifier: MIT AND Apache-2.0
//
// Atheros WMI station driver: scanning, association, WPA handshake glue and
// data path.
//
// The WMI command sequences and parameter layouts follow BlocksDS DSWiFi
// source/arm7/twl/ath/wmi.twl.c (Copyright (C) 2021 Max Thomas,
// (C) 2025 Antonio Niño Díaz, MIT license, see licenses/dswifi.txt), which are
// known to work with the DSi/3DS firmware. The scan table, connection state
// machine, WPA1 support and key handling are those of gen4-wpa by John Adler
// (arm7/src/wifi.c). Changed for Pico Cheat Menu: runs in the worker (see worker.h),
// connections come from the parasite with their key, a request of the game can cancel
// a connection, a module that stops answering ends the connection.

#include <string.h>

#include "ath.h"
#include "crypto.h"
#include "eapol.h"
#include "wifi.h"
#include "wifiBridge.h"
#include "worker.h"

#define WMI_CONNECT_CMD                   0x0001
#define WMI_DISCONNECT_CMD                0x0003
#define WMI_SYNCHRONIZE_CMD               0x0004
#define WMI_CREATE_PSTREAM_CMD            0x0005
#define WMI_START_SCAN_CMD                0x0007
#define WMI_SET_SCAN_PARAMS_CMD           0x0008
#define WMI_SET_BSS_FILTER_CMD            0x0009
#define WMI_SET_PROBED_SSID_CMD           0x000A
#define WMI_SET_DISCONNECT_TIMEOUT_CMD    0x000D
#define WMI_GET_CHANNEL_LIST_CMD          0x000E
#define WMI_SET_CHANNEL_PARAMS_CMD        0x0011
#define WMI_SET_POWER_MODE_CMD            0x0012
#define WMI_ADD_CIPHER_KEY_CMD            0x0016
#define WMI_TARGET_ERROR_REPORT_BITMASK   0x0022
#define WMI_WMIX_CMD                      0x002E
#define WMI_SET_KEEPALIVE_CMD             0x003D
#define WMI_SET_WSC_STATUS_CMD            0x0041
#define WMI_SET_HEARTBEAT_TIMEOUT_CMD     0x0047
#define WMIX_DBGLOG_CFG_MODULE_CMD        0x2009

#define WMI_READY_EVENT                   0x1001
#define WMI_CONNECT_EVENT                 0x1002
#define WMI_DISCONNECT_EVENT              0x1003
#define WMI_BSS_INFO_EVENT                0x1004
#define WMI_CMD_ERROR_EVENT               0x1005
#define WMI_REG_DOMAIN_EVENT              0x1006
#define WMI_SCAN_COMPLETE_EVENT           0x100A
#define WMI_TARGET_ERROR_REPORT_EVENT     0x100D

// WMI enumerations (AR6000 firmware generation used by the DSi)
#define NET_INFRA        1
#define DOT11_AUTH_OPEN  1
#define DOT11_AUTH_SHARED 2
#define AUTH_NONE        1
#define AUTH_WPA_PSK     3
#define AUTH_WPA2_PSK    5
#define CRYPT_NONE       1
#define CRYPT_WEP        2
#define CRYPT_TKIP       3
#define CRYPT_AES        4
#define KEY_USAGE_PAIRWISE 0
#define KEY_USAGE_GROUP    1
#define KEY_USAGE_GROUP_TX 3
#define CONNECT_CSA_FOLLOW_BSS 0x0020

#define BSS_FILTER_NONE    0
#define BSS_FILTER_ALL     1
#define BSS_FILTER_CURRENT 4

// What a scan asks for
#define PROBE_NOTHING      0
#define PROBE_SSID         1
#define PROBE_ANY          2

#define SCAN_FLAGS_ACTIVE  5

// Some channels only allow to listen. Access points announce themselves every 102 ms.
#define PASSIVE_SCAN_MS    110

enum
{
    WIFI_STATE_OFF = 0,
    WIFI_STATE_IDLE,
    WIFI_STATE_CONNECTING,
    WIFI_STATE_CONNECTED,   // associated and keys installed
};

static int state = WIFI_STATE_OFF;
static bool wmi_ready;
static bool scanning;
static bool assoc_event;
static bool disconnect_event;
static u16 disconnect_reason;
static u8 own_mac[6];
static u8 link_snr;

static wifi_bss bss_table[WIFI_MAX_BSS];
static int bss_count;
static u8 scan_seq = 1;

static wifi_bss cur;              // AP we are connecting/connected to
static bool cur_wpa;
static eapol_ctx eapol;
static u8 assoc_ie[40];
static u8 assoc_ie_len;

// Keys produced by the EAPOL module, installed after the reply is sent.
static struct
{
    bool pending;
    u8 idx;
    u8 cipher;
    u8 len;
    u8 key[32];
    u8 rsc[8];
} pend_ptk, pend_gtk;

static u32 rand_pool[5];
static u32 rand_ctr;

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

static int mhz_to_channel(unsigned mhz)
{
    if (mhz == 2484)
        return 14;
    if (mhz < 2412 || mhz > 2472)
        return 0;
    return 1 + (int)((mhz - 2412) / 5);
}

static u16 channel_to_mhz(int ch)
{
    return ch == 14 ? 2484 : (u16)(2412 + (ch - 1) * 5);
}

static void rand_stir(u32 extra)
{
    sha1_ctx c;
    u8 out[20];
    u32 noise[6] = { rand_ctr++, REG_VCOUNT, REG_TM0CNT_L | ((u32)REG_TM1CNT_L << 16),
                     worker_getTime(), extra, link_snr };
    sha1_init(&c);
    sha1_update(&c, rand_pool, sizeof(rand_pool));
    sha1_update(&c, noise, sizeof(noise));
    sha1_final(&c, out);
    memcpy(rand_pool, out, sizeof(rand_pool));
}

void eapol_platform_random(u8 *out, size_t len)
{
    while (len > 0)
    {
        rand_stir(len);
        size_t n = len < sizeof(rand_pool) ? len : sizeof(rand_pool);
        // Output a hash of the pool rather than the pool itself.
        sha1_ctx c;
        u8 h[20];
        sha1_init(&c);
        sha1_update(&c, "out", 3);
        sha1_update(&c, rand_pool, sizeof(rand_pool));
        sha1_final(&c, h);
        memcpy(out, h, n);
        out += n;
        len -= n;
    }
}

static void wmi_cmd(u16 cmd, const void *data, u16 len)
{
    ath_wmi_send(cmd, data, len);
}

static void wmi_cmd_u8(u16 cmd, u8 v)
{
    wmi_cmd(cmd, &v, 1);
}

static void wmi_cmd_u32(u16 cmd, u32 v)
{
    u8 b[4];
    put_le32(b, v);
    wmi_cmd(cmd, b, 4);
}

static void wmi_set_bss_filter(u8 filter)
{
    u8 b[8] = { filter, 0, 0, 0, 0, 0, 0, 0 };
    wmi_cmd(WMI_SET_BSS_FILTER_CMD, b, sizeof(b));
}

static void wmi_set_channel(u16 mhz)
{
    u8 b[6] = { 0, 0, 3 /* 11G */, 1, 0, 0 };
    put_le16(b + 4, mhz);
    wmi_cmd(WMI_SET_CHANNEL_PARAMS_CMD, b, sizeof(b));
}

static void wmi_set_scan_params(u8 flags, u16 maxact, u16 pas, u16 minact)
{
    u8 b[20];
    put_le16(b + 0, 0xFFFF);   // fg_start_period
    put_le16(b + 2, 0xFFFF);   // fg_end_period
    put_le16(b + 4, 0xFFFF);   // bg_period
    put_le16(b + 6, maxact);   // maxact_chdwell_time
    put_le16(b + 8, pas);      // pas_chdwell_time
    b[10] = 3;                 // shortScanRatio
    b[11] = flags;             // scanCtrlFlags
    put_le16(b + 12, minact);  // minact_chdwell_time
    put_le16(b + 14, 0);       // maxact_scan_per_ssid
    put_le32(b + 16, 0);       // max_dfsch_act_time
    wmi_cmd(WMI_SET_SCAN_PARAMS_CMD, b, sizeof(b));
}

static void wmi_set_probed_ssid(u8 index, u8 flag, const u8 *ssid, int len)
{
    u8 b[35];
    memset(b, 0, sizeof(b));
    b[0] = index;
    b[1] = flag;
    b[2] = (u8)len;
    if (len)
        memcpy(b + 3, ssid, (size_t)len);
    wmi_cmd(WMI_SET_PROBED_SSID_CMD, b, sizeof(b));
}

// Lets every scan also ask for the networks of the connections by their names: an access
// point answers at once, and one that hides its name only answers to that.
static void probe_connections(void)
{
    for (u32 i = 0; i < WIFI_BRIDGE_CONNECTION_COUNT; i++)
    {
        const wifi_bridge_connection_t *c = &wifiBridge_header.connections[i];
        wmi_set_probed_ssid((u8)(i + 1), c->ssidLength ? PROBE_SSID : PROBE_NOTHING, c->ssid, c->ssidLength);
    }
}

static void wmi_start_scan(void)
{
    u8 b[20];
    memset(b, 0, sizeof(b));
    put_le32(b + 8, 20); // homeDwellTime
    wmi_cmd(WMI_START_SCAN_CMD, b, sizeof(b));
}

static void wmi_add_key(u8 idx, u8 usage, u8 crypt, const u8 *key, u8 len,
                        const u8 *rsc)
{
    u8 b[45];
    memset(b, 0, sizeof(b));
    b[0] = idx;
    b[1] = crypt;
    b[2] = usage;
    b[3] = len;
    if (rsc)
        memcpy(b + 4, rsc, 8);
    if (crypt == CRYPT_TKIP && len == 32)
    {
        // Firmware expects TK | Tx MIC | Rx MIC from the station's point of
        // view; 802.11 orders Michael keys from the authenticator's.
        memcpy(b + 12, key, 16);
        memcpy(b + 28, key + 24, 8);
        memcpy(b + 36, key + 16, 8);
    }
    else
    {
        memcpy(b + 12, key, len > 32 ? 32 : len);
    }
    b[44] = 3; // KEY_OP_INIT_TSC | KEY_OP_INIT_RSC
    wmi_cmd(WMI_ADD_CIPHER_KEY_CMD, b, sizeof(b));
}

static u8 cipher_to_crypt(u8 cipher)
{
    switch (cipher)
    {
        case CIPHER_TKIP:
            return CRYPT_TKIP;
        case CIPHER_CCMP:
            return CRYPT_AES;
        case CIPHER_WEP40:
        case CIPHER_WEP104:
            return CRYPT_WEP;
        default:
            return CRYPT_NONE;
    }
}

// ---------------------------------------------------------------------------
// Events
// ---------------------------------------------------------------------------

static void parse_cipher_suites(wifi_bss *b, const u8 *p, u32 len, bool rsn)
{
    // p points after the version field. Layout: group(4) | n(2) | pairwise(4n)
    // | m(2) | akm(4m) ...
    static const u8 oui_rsn[3] = { 0x00, 0x0F, 0xAC };
    static const u8 oui_wpa[3] = { 0x00, 0x50, 0xF2 };
    const u8 *oui = rsn ? oui_rsn : oui_wpa;

    if (len < 4)
        return;
    if (memcmp(p, oui, 3) == 0)
        b->group_cipher = p[3];
    p += 4;
    len -= 4;

    b->pairwise_cipher = CIPHER_NONE;
    if (len < 2)
        return;
    u16 n = le16(p);
    p += 2;
    len -= 2;
    for (u16 i = 0; i < n && len >= 4; i++, p += 4, len -= 4)
    {
        if (memcmp(p, oui, 3) != 0)
            continue;
        if (p[3] == CIPHER_CCMP)
            b->pairwise_cipher = CIPHER_CCMP;
        else if (p[3] == CIPHER_TKIP && b->pairwise_cipher != CIPHER_CCMP)
            b->pairwise_cipher = CIPHER_TKIP;
    }

    if (len < 2)
        return;
    n = le16(p);
    p += 2;
    len -= 2;
    b->psk = 0;
    for (u16 i = 0; i < n && len >= 4; i++, p += 4, len -= 4)
    {
        if (memcmp(p, oui, 3) == 0 && p[3] == 2)
            b->psk = 1;
    }
}

static void on_bss_info(const u8 *d, u32 len)
{
    // u16 channel(MHz) u8 frametype u8 snr s16 rssi u8 bssid[6] u32 ieMask,
    // then the beacon/probe response body.
    if (len < 16 + 12)
        return;

    const u8 *body = d + 16;
    u32 body_len = len - 16;
    int ch = mhz_to_channel(le16(d));
    u8 snr = d[3];

    if (snr < 8)
        return;

    wifi_bss b;
    memset(&b, 0, sizeof(b));
    memcpy(b.bssid, d + 6, 6);
    b.snr = snr;
    b.channel = (u8)ch;
    b.beacon_period = le16(body + 8);
    b.capability = le16(body + 10);
    b.privacy = (b.capability & 0x0010) ? 1 : 0;
    b.dtim_period = 1;

    const u8 *ie = body + 12;
    u32 left = body_len - 12;
    bool have_rsn = false;

    while (left >= 2)
    {
        u8 id = ie[0], l = ie[1];
        if ((u32)l + 2 > left)
            break;
        const u8 *v = ie + 2;

        if (id == 0 && l <= 32)
        {
            memcpy(b.ssid, v, l);
            b.ssid_len = l;
        }
        else if (id == 3 && l >= 1)
        {
            if (v[0] >= 1 && v[0] <= 14)
                b.channel = v[0];
        }
        else if (id == 5 && l >= 2)
        {
            b.dtim_period = v[1] ? v[1] : 1;
        }
        else if (id == 48 && l >= 2 && le16(v) == 1)
        {
            have_rsn = true;
            b.proto = 2;
            parse_cipher_suites(&b, v + 2, l - 2u, true);
        }
        else if (id == 221 && l >= 8 && !have_rsn && v[0] == 0x00 &&
                 v[1] == 0x50 && v[2] == 0xF2 && v[3] == 0x01 && le16(v + 4) == 1)
        {
            b.proto = 1;
            parse_cipher_suites(&b, v + 6, l - 6u, false);
        }

        ie += 2u + l;
        left -= 2u + l;
    }

    b.seq = scan_seq;

    // Hidden networks report an empty/zero SSID; keep any SSID learned from
    // a probe response.
    for (int i = 0; i < bss_count; i++)
    {
        if (memcmp(bss_table[i].bssid, b.bssid, 6) == 0)
        {
            if (b.ssid_len == 0 || b.ssid[0] == 0)
            {
                memcpy(b.ssid, bss_table[i].ssid, 32);
                b.ssid_len = bss_table[i].ssid_len;
            }
            bss_table[i] = b;
            return;
        }
    }
    if (bss_count < WIFI_MAX_BSS)
    {
        bss_table[bss_count++] = b;
        return;
    }
    // Table full: replace the stalest entry (largest generation distance).
    int victim = 0;
    u8 worst = 0;
    for (int i = 0; i < bss_count; i++)
    {
        u8 age = (u8)(scan_seq - bss_table[i].seq);
        if (age > worst || (age == worst && bss_table[i].snr < bss_table[victim].snr))
        {
            worst = age;
            victim = i;
        }
    }
    bss_table[victim] = b;
}

static void on_connect(const u8 *d, u32 len)
{
    // u16 channel, u8 bssid[6], u16 listen, u16 beacon, u32 nwtype,
    // u8 beaconIeLen, u8 assocReqLen, u8 assocRespLen, u8 assocInfo[]
    assoc_event = true;
    assoc_ie_len = 0;

    if (len < 19)
        return;
    u8 beacon_len = d[16], req_len = d[17];
    if ((u32)19 + beacon_len + req_len > len || req_len < 4)
        return;

    // The association request body: capability(2) listen interval(2) IEs...
    const u8 *ie = d + 19 + beacon_len + 4;
    u32 left = req_len - 4u;
    while (left >= 2)
    {
        u8 id = ie[0], l = ie[1];
        if ((u32)l + 2 > left)
            break;
        bool rsn = id == 48;
        bool wpa = id == 221 && l >= 4 && ie[2] == 0x00 && ie[3] == 0x50 &&
                   ie[4] == 0xF2 && ie[5] == 0x01;
        if ((rsn || wpa) && (u32)l + 2 <= sizeof(assoc_ie))
        {
            memcpy(assoc_ie, ie, (size_t)l + 2);
            assoc_ie_len = (u8)(l + 2);
            // Message 1 may be processed in this same poll, so apply the IE
            // now: the AP compares it byte for byte with message 2.
            if (cur_wpa)
                eapol_set_ie(&eapol, assoc_ie, assoc_ie_len);
            return;
        }
        ie += 2u + l;
        left -= 2u + l;
    }
}

void wifi_on_wmi_event(u16 id, const u8 *d, u32 len)
{
    switch (id)
    {
        case WMI_READY_EVENT:
            if (len >= 6)
                memcpy(own_mac, d, 6);
            break;

        case WMI_REG_DOMAIN_EVENT:
        {
            // Required before the firmware accepts most commands.
            u32 addr = ath_read_intern(ath_host_interest());
            ath_write_intern(addr, 0x3);
            wmi_set_scan_params(0, 20, 50, 0);
            u8 b[12];
            put_le32(b, WMIX_DBGLOG_CFG_MODULE_CMD);
            put_le32(b + 4, 0xFFFFFFFF);
            put_le32(b + 8, 0);
            wmi_cmd(WMI_WMIX_CMD, b, sizeof(b));
            wmi_ready = true;
            break;
        }

        case WMI_SCAN_COMPLETE_EVENT:
            scanning = false;
            break;

        case WMI_BSS_INFO_EVENT:
            on_bss_info(d, len);
            break;

        case WMI_CONNECT_EVENT:
            on_connect(d, len);
            break;

        case WMI_DISCONNECT_EVENT:
            disconnect_reason = (len > 8) ? d[8] : 0;
            disconnect_event = true;
            if (state == WIFI_STATE_CONNECTED)
            {
                state = WIFI_STATE_IDLE;
                wifi_onConnectionLost(disconnect_reason);
            }
            break;

        case WMI_CMD_ERROR_EVENT:
        case WMI_TARGET_ERROR_REPORT_EVENT:
            wmi_cmd_u32(WMI_TARGET_ERROR_REPORT_BITMASK, 0x7F);
            break;

        default:
            break;
    }
}

// ---------------------------------------------------------------------------
// Data path
// ---------------------------------------------------------------------------

static void send_eapol_frame(const u8 *frame, size_t len)
{
    u8 pkt[16 + 8 + 160] __attribute__((aligned(4)));
    if (len > 160)
        return;
    pkt[0] = 0x00;
    pkt[1] = 0x1C;
    memcpy(pkt + 2, cur.bssid, 6);
    memcpy(pkt + 8, own_mac, 6);
    put_be16(pkt + 14, (u16)(8 + len));
    static const u8 snap[8] = { 0xAA, 0xAA, 0x03, 0, 0, 0, 0x88, 0x8E };
    memcpy(pkt + 16, snap, 8);
    memcpy(pkt + 24, frame, len);
    ath_data_send(pkt, (u16)(24 + len), 0);
}

void eapol_platform_send(const u8 *frame, size_t len)
{
    send_eapol_frame(frame, len);
}

void eapol_platform_install_key(bool group, u8 idx, u8 cipher, const u8 *key,
                                size_t key_len, const u8 *rsc)
{
    typeof(pend_ptk) *p = group ? &pend_gtk : &pend_ptk;
    p->pending = true;
    p->idx = idx;
    p->cipher = cipher;
    p->len = (u8)(key_len > 32 ? 32 : key_len);
    memcpy(p->key, key, p->len);
    memset(p->rsc, 0, 8);
    if (rsc)
        memcpy(p->rsc, rsc, 8);
}

static void install_pending_keys(void)
{
    if (!pend_ptk.pending && !pend_gtk.pending)
        return;

    // Barrier so the EAPOL reply leaves unencrypted before keys change
    // (same sequence as DSWiFi's wmi_post_handshake()).
    u16 dummy = 0x0200;
    wmi_cmd_u8(WMI_SYNCHRONIZE_CMD, 1);
    ath_data_send((const u8 *)&dummy, 2, 0);
    ath_data_send((const u8 *)&dummy, 2, 0);

    if (pend_ptk.pending)
    {
        wmi_add_key(0, KEY_USAGE_PAIRWISE, cipher_to_crypt(pend_ptk.cipher),
                    pend_ptk.key, pend_ptk.len, NULL);
        pend_ptk.pending = false;
    }
    if (pend_gtk.pending)
    {
        wmi_add_key(pend_gtk.idx, KEY_USAGE_GROUP,
                    cipher_to_crypt(pend_gtk.cipher), pend_gtk.key,
                    pend_gtk.len, pend_gtk.rsc);
        pend_gtk.pending = false;
    }

    wmi_cmd_u8(WMI_SYNCHRONIZE_CMD, 1);
    memset(&pend_ptk, 0, sizeof(pend_ptk));
    memset(&pend_gtk, 0, sizeof(pend_gtk));
}

void wifi_on_data(const u8 *pkt, u32 len)
{
    // u8 rssi, u8 flags, dst[6], src[6], u16 length (BE), payload (LLC...)
    if (len < 16 + 8)
        return;

    u8 rssi = pkt[0];
    const u8 *dst = pkt + 2;
    const u8 *src = pkt + 8;
    u16 plen = be16(pkt + 14);
    const u8 *payload = pkt + 16;

    if ((u32)plen + 16 > len)
        plen = (u16)(len - 16);
    if (plen < 8)
        return;

    link_snr = rssi;
    rand_stir(rssi);

    if (payload[0] == 0xAA && payload[1] == 0xAA && payload[6] == 0x88 &&
        payload[7] == 0x8E)
    {
        if (cur_wpa && (state == WIFI_STATE_CONNECTING || state == WIFI_STATE_CONNECTED))
        {
            eapol_rx(&eapol, payload + 8, plen - 8u);
            install_pending_keys();
        }
        return;
    }

    if (state == WIFI_STATE_CONNECTED)
        wifi_onReceive(dst, src, payload, plen, rssi);
}

bool wifi_send(const u8 *dst, const u8 *llc_payload, u16 len)
{
    static u8 pkt[16 + 1600] __attribute__((aligned(4)));

    if (state != WIFI_STATE_CONNECTED || len > 1600)
        return false;

    pkt[0] = 0;
    pkt[1] = 0;
    memcpy(pkt + 2, dst, 6);
    memcpy(pkt + 8, own_mac, 6);
    put_be16(pkt + 14, len);
    memcpy(pkt + 16, llc_payload, len);
    ath_data_send(pkt, (u16)(16 + len), 0x2008);
    return true;
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

static bool wait_until(volatile bool *flag, bool want, u32 timeout_ms)
{
    u32 start = worker_getTime();
    while (*flag != want)
    {
        ath_poll();
        if (*flag == want)
            break;
        if (worker_getTime() - start > WORKER_MS(timeout_ms) || ath_is_lost())
            return false;
        worker_sleep(2);
    }
    return true;
}

bool wifi_start(void)
{
    if (state != WIFI_STATE_OFF)
        return true;

    wmi_ready = false;
    scanning = false;
    memset(own_mac, 0, sizeof(own_mac));

    if (ath_init() != 0)
    {
        ath_shutdown();
        return false;
    }

    if (!wait_until((volatile bool *)&wmi_ready, true, 3000))
    {
        ath_shutdown();
        return false;
    }

    wmi_cmd_u32(WMI_TARGET_ERROR_REPORT_BITMASK, 0x7F);
    wmi_cmd_u32(WMI_SET_HEARTBEAT_TIMEOUT_CMD, 0);
    wmi_cmd(WMI_GET_CHANNEL_LIST_CMD, NULL, 0);
    wmi_set_bss_filter(BSS_FILTER_NONE);
    probe_connections();

    rand_stir(le32(own_mac));
    state = WIFI_STATE_IDLE;
    return true;
}

void wifi_stop(void)
{
    if (state == WIFI_STATE_OFF)
        return;
    if (state != WIFI_STATE_IDLE)
        wifi_disconnect();
    ath_shutdown();
    state = WIFI_STATE_OFF;
}

bool wifi_isConnected(void)
{
    return state == WIFI_STATE_CONNECTED;
}

const u8 *wifi_getMacAddress(void)
{
    return own_mac;
}

u32 wifi_getSignal(void)
{
    return link_snr;
}

void wifi_startResults(void)
{
    scan_seq++;
    if (scan_seq == 0)
        scan_seq = 1;
}

bool wifi_isNewResult(const wifi_bss *b)
{
    return b->seq == scan_seq;
}

bool wifi_scanChannel(int channel, const u8 *ssid, int ssid_len, u32 dwell_ms)
{
    if (state != WIFI_STATE_IDLE || channel < 1 || channel > 14)
        return false;

    if (dwell_ms < 40)
        dwell_ms = 40;
    if (dwell_ms > 200)
        dwell_ms = 200;

    wmi_set_probed_ssid(0, ssid_len ? PROBE_SSID : PROBE_ANY, ssid, ssid_len);
    wmi_set_channel(channel_to_mhz(channel));
    wmi_set_scan_params(SCAN_FLAGS_ACTIVE, (u16)dwell_ms, PASSIVE_SCAN_MS, (u16)dwell_ms);
    wmi_set_bss_filter(BSS_FILTER_ALL);
    scanning = true;
    wmi_start_scan();

    bool ok = wait_until((volatile bool *)&scanning, false, dwell_ms + 400);
    wmi_set_bss_filter(BSS_FILTER_NONE);
    return ok;
}

u32 wifi_getResults(const wifi_bss **list)
{
    *list = bss_table;
    return bss_count;
}

const wifi_bss *wifi_findResult(const u8 *bssid)
{
    for (int i = 0; i < bss_count; i++)
    {
        if (memcmp(bss_table[i].bssid, bssid, 6) == 0)
            return &bss_table[i];
    }
    return NULL;
}

static void create_pstream(void)
{
    u8 b[64];
    memset(b, 0, sizeof(b));
    put_le32(b + 0, 20);        // minServiceInt
    put_le32(b + 4, 20);        // maxServiceInt
    put_le32(b + 8, 9999999);   // inactivityInt
    put_le32(b + 12, 0xFFFFFFFF); // suspensionInt
    put_le32(b + 16, 0);        // serviceStartTime
    put_le32(b + 20, 83200);    // minDataRate
    put_le32(b + 24, 83200);    // meanDataRate
    put_le32(b + 28, 83200);    // peakDataRate
    put_le32(b + 32, 0);        // maxBurstSize
    put_le32(b + 36, 0);        // delayBound
    put_le32(b + 40, 6000000);  // minPhyRate
    put_le32(b + 44, 8192);     // sba
    put_le32(b + 48, 0);        // mediumTime
    put_le16(b + 52, 0x80D0);   // nominalMSDU
    put_le16(b + 54, 0x0D0);    // maxMSDU
    b[56] = 0;                  // trafficClass
    b[57] = 2;                  // trafficDirection
    b[58] = 0xFF;               // rxQueueNum
    b[59] = 1;                  // trafficType
    b[60] = 0;                  // voicePSCapability
    b[61] = 5;                  // tsid
    b[62] = 0;                  // userPriority
    wmi_cmd(WMI_CREATE_PSTREAM_CMD, b, 63);
}

bool wifi_connect(const wifi_bss *bss, const wifi_bridge_connection_t *cfg, bool wep_shared)
{
    if (state != WIFI_STATE_IDLE)
        return false;

    cur = *bss;
    cur_wpa = false;
    memset(&pend_ptk, 0, sizeof(pend_ptk));
    memset(&pend_gtk, 0, sizeof(pend_gtk));

    u8 dot11 = DOT11_AUTH_OPEN, auth = AUTH_NONE;
    u8 pair = CRYPT_NONE, group = CRYPT_NONE;
    u8 sec = cfg ? cfg->security : WIFI_SECURITY_OPEN;

    if (sec == WIFI_SECURITY_WEP)
    {
        u8 klen = (cfg->wepMode & 3) == 1 ? 5 : (cfg->wepMode & 3) == 2 ? 13 : 16;
        wmi_add_key(0, KEY_USAGE_GROUP_TX, CRYPT_WEP, cfg->wepKey, klen, NULL);
        for (u8 i = 1; i < 4; i++)
            wmi_add_key(i, KEY_USAGE_GROUP, CRYPT_WEP, cfg->wepKey, klen, NULL);
        dot11 = wep_shared ? DOT11_AUTH_SHARED : DOT11_AUTH_OPEN;
        pair = group = CRYPT_WEP;
    }
    else if (sec >= WIFI_SECURITY_WPA_TKIP)
    {
        // Prefer what the AP actually advertises; fall back to the stored
        // DSi setting if the beacon was not parsed.
        u8 proto = bss->proto ? (bss->proto == 2 ? EAPOL_PROTO_RSN : EAPOL_PROTO_WPA)
                              : ((sec == WIFI_SECURITY_WPA2_TKIP || sec == WIFI_SECURITY_WPA2_AES)
                                     ? EAPOL_PROTO_RSN : EAPOL_PROTO_WPA);
        u8 pc = bss->pairwise_cipher ? bss->pairwise_cipher
                                     : ((sec == WIFI_SECURITY_WPA_AES || sec == WIFI_SECURITY_WPA2_AES)
                                            ? CIPHER_CCMP : CIPHER_TKIP);
        u8 gc = bss->group_cipher ? bss->group_cipher : pc;

        eapol_start(&eapol, cfg->pmk, own_mac, bss->bssid, proto, pc, gc);
        cur_wpa = true;

        auth = proto == EAPOL_PROTO_RSN ? AUTH_WPA2_PSK : AUTH_WPA_PSK;
        pair = cipher_to_crypt(pc);
        group = cipher_to_crypt(gc);
    }

    // Connection setup sequence (from DSWiFi)
    wmi_set_bss_filter(BSS_FILTER_CURRENT);
    wmi_set_scan_params(SCAN_FLAGS_ACTIVE, 200, 200, 200);
    wmi_set_channel(channel_to_mhz(bss->channel));
    ath_wmi_set_hdr(0x2008);
    wmi_cmd_u8(WMI_SYNCHRONIZE_CMD, 0);
    ath_wmi_set_hdr(0);
    wmi_cmd_u8(WMI_SET_POWER_MODE_CMD, 2);
    wmi_cmd_u8(WMI_SYNCHRONIZE_CMD, 0);
    create_pstream();
    wmi_cmd_u8(WMI_SET_WSC_STATUS_CMD, 0);
    wmi_cmd_u8(WMI_SET_DISCONNECT_TIMEOUT_CMD, 5);
    wmi_cmd_u8(WMI_SET_KEEPALIVE_CMD, 0);

    u8 c[52];
    memset(c, 0, sizeof(c));
    c[0] = NET_INFRA;
    c[1] = dot11;
    c[2] = auth;
    c[3] = pair;
    c[4] = 0;
    c[5] = group;
    c[6] = 0;
    c[7] = bss->ssid_len;
    memcpy(c + 8, bss->ssid, bss->ssid_len);
    put_le16(c + 40, channel_to_mhz(bss->channel));
    memcpy(c + 42, bss->bssid, 6);
    put_le32(c + 48, CONNECT_CSA_FOLLOW_BSS);

    assoc_event = false;
    disconnect_event = false;
    assoc_ie_len = 0;
    state = WIFI_STATE_CONNECTING;
    wmi_cmd(WMI_CONNECT_CMD, c, sizeof(c));

    u32 start = worker_getTime();
    while (worker_getTime() - start < WORKER_MS(12000) && !ath_is_lost() && !wifi_isCanceled())
    {
        ath_poll();
        if (disconnect_event)
            break;
        if (assoc_event)
        {
            if (!cur_wpa || eapol_is_complete(&eapol))
            {
                if (!cur_wpa)
                {
                    u16 dummy = 0x0200;
                    wmi_cmd_u8(WMI_SYNCHRONIZE_CMD, 1);
                    ath_data_send((const u8 *)&dummy, 2, 0);
                    ath_data_send((const u8 *)&dummy, 2, 0);
                    wmi_cmd_u8(WMI_SYNCHRONIZE_CMD, 1);
                }
                state = WIFI_STATE_CONNECTED;
                return true;
            }
        }
        worker_sleep(2);
    }

    wmi_cmd(WMI_DISCONNECT_CMD, NULL, 0);
    for (int i = 0; i < 10 && !ath_is_lost() && !disconnect_event; i++)
    {
        ath_poll();
        worker_sleep(2);
    }
    state = WIFI_STATE_IDLE;
    return false;
}

void wifi_disconnect(void)
{
    if (state != WIFI_STATE_CONNECTED && state != WIFI_STATE_CONNECTING)
        return;
    disconnect_event = false;
    state = WIFI_STATE_IDLE; // no link-lost upcall for our own disconnect
    wmi_cmd(WMI_DISCONNECT_CMD, NULL, 0);
    for (int i = 0; i < 10 && !ath_is_lost() && !disconnect_event; i++)
    {
        ath_poll();
        worker_sleep(2);
    }
    cur_wpa = false;
    memset(&eapol, 0, sizeof(eapol));
}

void wifi_poll(void)
{
    ath_poll();
    if (state == WIFI_STATE_CONNECTED && ath_is_lost())
    {
        state = WIFI_STATE_IDLE;
        wifi_onConnectionLost(0);
    }
}
