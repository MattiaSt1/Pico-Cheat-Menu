// SPDX-License-Identifier: Apache-2.0
//
// Station-mode driver on top of the Atheros WMI interface: scanning, association
// (open/WEP/WPA/WPA2-PSK) and data transfer. All functions run in the worker (see
// worker.h).
//
// From gen4-wpa by John Adler (arm7/src/wifi.h). Changed for Pico Cheat Menu, see wifi.c.

#pragma once
#include "hardware.h"
#include "WifiBridgeDefinitions.h"

#define WIFI_MAX_BSS 32

typedef struct
{
    u8 bssid[6];
    u8 ssid[32];
    u8 ssid_len;
    u8 channel;
    u8 snr;
    u8 privacy;          // capability privacy bit
    u8 proto;            // 0 none, 1 WPA, 2 RSN (preferred if both)
    u8 group_cipher;     // CIPHER_* (eapol.h)
    u8 pairwise_cipher;  // best supported pairwise cipher
    u8 psk;              // AKM includes PSK
    u16 capability;
    u16 beacon_period;
    u8 dtim_period;
    u8 seq;              // scan generation that last saw this BSS
} wifi_bss;

/// @brief Turns the module on. Returns false if it does not work.
bool wifi_start(void);

/// @brief Turns the module off and selects the Wi-Fi of the DS again.
void wifi_stop(void);

/// @brief Handles what the module has received. Must be called often while the module is on.
void wifi_poll(void);

bool wifi_isConnected(void);
const u8 *wifi_getMacAddress(void);

/// @brief Returns the signal strength of the network at the last packet, in dB.
u32 wifi_getSignal(void);

/// @brief Starts a new scan. The results of earlier scans stay, so that the security of a network is still known when
///        the game joins it, but \see wifi_isNewResult returns false for them.
void wifi_startResults(void);

/// @brief Looks for networks on a channel (1-14).
/// @param ssid The name to look for, if \p ssid_len is not 0.
/// @param dwell_ms The time in milliseconds.
bool wifi_scanChannel(int channel, const u8 *ssid, int ssid_len, u32 dwell_ms);

/// @brief Returns the number of networks that were found.
u32 wifi_getResults(const wifi_bss **list);
bool wifi_isNewResult(const wifi_bss *b);

/// @brief Finds a network by its BSSID, or returns \c NULL.
const wifi_bss *wifi_findResult(const u8 *bssid);

/// @brief Joins a network. Returns whether it is connected, with its keys.
/// @param cfg The connection of the console, or \c NULL for a network without a key.
/// @param wep_shared Whether a network with a WEP key uses shared key authentication.
bool wifi_connect(const wifi_bss *bss, const wifi_bridge_connection_t *cfg, bool wep_shared);
void wifi_disconnect(void);

/// @brief Sends data, which starts with an LLC header.
bool wifi_send(const u8 *dst, const u8 *llc_payload, u16 len);

// Implemented by the user of the driver (wirelessManager.c).

/// @brief Called for received data, which starts with an LLC header.
void wifi_onReceive(const u8* destination, const u8* source, const u8* data, u32 size, u32 signal);

/// @brief Called when the network has ended the connection.
void wifi_onConnectionLost(u32 reason);

/// @brief Returns whether the game does not want the connection anymore that \see wifi_connect is waiting for.
bool wifi_isCanceled(void);
