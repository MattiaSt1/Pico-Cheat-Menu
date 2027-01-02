// SPDX-License-Identifier: MIT AND Apache-2.0
//
// Atheros AR600x (DSi/3DS wifi module) access over SDIO: mailbox transport,
// BMI firmware start and HTC service setup. Higher level WMI handling lives
// in wifi.c. Everything here runs in the worker (see worker.h).
// From gen4-wpa by John Adler (arm7/src/ath.h).

#pragma once
#include "hardware.h"

#define MBOXPKT_HTC    0
#define MBOXPKT_WMI    1
#define MBOXPKT_DATA   2

#define MBOXPKT_NOACK  0
#define MBOXPKT_REQACK 1

// Power the module up in DSi (Atheros) mode, initialise SDIO, restart the
// already-loaded firmware and run the HTC handshake. Returns 0 on success.
int ath_init(void);

// Stop receiving and switch the radio path back to the old NDS wifi.
void ath_shutdown(void);

// Process all pending packets from the card (non-blocking).
void ath_poll(void);

// Whether the card stopped answering.
bool ath_is_lost(void);

// Send a WMI command (`data` excludes the 2-byte command id).
void ath_wmi_send(u16 cmd, const void *data, u16 len);

// Set the value of the 16-bit "unknown" mailbox header field used for the
// following WMI commands (0x2008 for the first SYNCHRONIZE before connect).
void ath_wmi_set_hdr(u16 v);

// Send a data packet (802.3-style header as built by wifi.c).
void ath_data_send(const u8 *pkt, u16 len, u16 hdr);

// Callbacks implemented by wifi.c
void wifi_on_wmi_event(u16 id, const u8 *data, u32 len);
void wifi_on_data(const u8 *pkt, u32 len);

// Card information
u32 ath_host_interest(void);
u32 ath_read_intern(u32 addr);
void ath_write_intern(u32 addr, u32 val);
