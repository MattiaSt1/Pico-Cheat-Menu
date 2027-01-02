// SPDX-License-Identifier: MIT AND Apache-2.0
//
// TMIO SDIO host controller (DSi Atheros wifi). See sdio.c.
// From gen4-wpa by John Adler (arm7/src/sdio.h).

#pragma once
#include "hardware.h"

#define SDIO_BLOCK_SIZE 128

// TMIO command word: bits 0-5 index, 8-10 response type, 11 data, 12 read,
// 13 multi-block, 14 secure.
#define SDIO_RESP_NONE      3
#define SDIO_RESP_48        4
#define SDIO_RESP_48_BUSY   5
#define SDIO_RESP_136       6
#define SDIO_RESP_48_OCR    7

#define SDIO_CMD_DATA       (1u << 11)
#define SDIO_CMD_READ       (1u << 12)
#define SDIO_CMD_MULTI      (1u << 13)
#define SDIO_CMD_SECURE     (1u << 14)

#define SDIO_MKCMD(idx, resp) ((u16)((idx) | ((resp) << 8)))

#define SDIO_STATUS_RESP    1
#define SDIO_STATUS_DATAEND 2
#define SDIO_STATUS_ERROR   4

typedef struct
{
    u16 address;    // RCA
    u8 port;
    u8 bus_width;   // 1 or 4
    u16 clk_div;    // SDIO_CLK_CNT divider bits
    u32 resp;
    u32 status;
} sdio_ctx;

void sdio_controller_init(void);
void sdio_set_clock(u16 div);
void sdio_select(sdio_ctx *ctx);
void sdio_stop(void);
int sdio_command(sdio_ctx *ctx, u16 cmd, u32 arg, void *buf, u32 len,
                 u16 blk_size);

// Sends a command without data twice, with as little time as possible in
// between. Only the low half of the second argument may differ.
int sdio_command_twice(u16 cmd, u32 arg1, u32 arg2);
