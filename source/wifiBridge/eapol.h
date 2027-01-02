// SPDX-License-Identifier: Apache-2.0
//
// From gen4-wpa by John Adler (arm7/src/eapol.h).
//
// Minimal WPA/WPA2-PSK supplicant: EAPOL-Key 4-way handshake and group key
// handshake (IEEE 802.11i-2004 section 8.5, WPA1 "vendor" variant included).
//
// The module is platform independent. The platform provides three hooks
// (declared at the bottom) and feeds received EAPOL frames to eapol_rx().

#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Cipher suite selectors (last octet of 00-0F-AC-xx / 00-50-F2-xx).
#define CIPHER_NONE 0
#define CIPHER_WEP40 1
#define CIPHER_TKIP 2
#define CIPHER_CCMP 4
#define CIPHER_WEP104 5

#define EAPOL_PROTO_RSN 0 // WPA2 (RSN IE, element 0x30)
#define EAPOL_PROTO_WPA 1 // WPA1 (vendor IE 00-50-F2-01)

typedef struct
{
    // Configuration (set before connecting)
    uint8_t pmk[32];
    uint8_t own_mac[6];
    uint8_t ap_mac[6];
    uint8_t proto;          // EAPOL_PROTO_*
    uint8_t pairwise;       // CIPHER_*
    uint8_t group;          // CIPHER_*

    // State
    uint8_t anonce[32];
    uint8_t snonce[32];
    uint8_t ptk[64];        // KCK(16) | KEK(16) | TK(16 or 32)
    uint8_t replay[8];
    bool replay_valid;
    bool ptk_valid;
    bool ptk_installed;
    bool gtk_installed;
    uint8_t gtk_idx;

    // RSN/WPA IE from our association request, if known (see eapol_set_ie)
    uint8_t ie[40];
    uint8_t ie_len;
} eapol_ctx;

// Reset handshake state and set the per-connection parameters.
void eapol_start(eapol_ctx *ctx, const uint8_t pmk[32],
                 const uint8_t own_mac[6], const uint8_t ap_mac[6],
                 uint8_t proto, uint8_t pairwise, uint8_t group);

// Builds the RSN/WPA information element the station advertises in its
// association request (and must repeat in message 2). Returns its length.
// If eapol_set_ie() was called, that exact IE is returned instead.
size_t eapol_build_ie(const eapol_ctx *ctx, uint8_t *out);

// Overrides the IE sent in message 2 with the one actually used in the
// association request (the AP compares them byte for byte).
void eapol_set_ie(eapol_ctx *ctx, const uint8_t *ie, size_t len);

// Process an EAPOL frame (starting at the protocol version byte; no LLC/SNAP).
// Returns 0 if consumed, <0 if invalid/ignored.
int eapol_rx(eapol_ctx *ctx, const uint8_t *frame, size_t len);

// True once the pairwise key and at least one group key are installed.
bool eapol_is_complete(const eapol_ctx *ctx);

// ---------------------------------------------------------------------------
// Platform hooks
// ---------------------------------------------------------------------------

// Send an EAPOL frame (version byte onwards) to the AP.
void eapol_platform_send(const uint8_t *frame, size_t len);

// Install a pairwise (group == false) or group key. `key` is in IEEE 802.11
// order (for TKIP: TK | Michael Tx(authenticator) | Michael Rx). `rsc` is the
// 8-byte receive sequence counter for group keys (may be NULL).
void eapol_platform_install_key(bool group, uint8_t idx, uint8_t cipher,
                                const uint8_t *key, size_t key_len,
                                const uint8_t *rsc);

// Fill `out` with `len` random bytes (used for the SNonce).
void eapol_platform_random(uint8_t *out, size_t len);
