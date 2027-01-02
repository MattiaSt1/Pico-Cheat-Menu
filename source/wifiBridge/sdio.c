// SPDX-License-Identifier: MIT AND Apache-2.0
//
// TMIO SDIO host controller driver for the DSi Atheros module.
//
// Derived from BlocksDS DSWiFi source/arm7/twl/sdio.twl.c
//   Copyright (C) 2021 Max Thomas (MIT license, see licenses/dswifi.txt)
// From gen4-wpa by John Adler (arm7/src/sdio.c). Changes there: CPU-driven 32-bit FIFO transfers only (no NDMA), FIFO
// handshake as used by the DSi SD/MMC drivers, bounded timeouts, no logging.
// Changed for Pico Cheat Menu: shorter timeouts, since the driver runs in interrupts, a restart of
// the controller after them, and sdio_command_twice.

#include "sdio.h"

// About 10 ms. The card answers in microseconds.
#define TIMEOUT_LOOPS 0x4000

static inline u16 rd16(u32 reg)
{
    return REG16(SDIO_BASE + reg);
}

static inline u32 rd32(u32 reg)
{
    return REG32(SDIO_BASE + reg);
}

static inline void wr16(u32 reg, u16 v)
{
    REG16(SDIO_BASE + reg) = v;
}

static inline void wr32(u32 reg, u32 v)
{
    REG32(SDIO_BASE + reg) = v;
}

static inline void mask16(u32 reg, u16 clear, u16 set)
{
    wr16(reg, (u16)((rd16(reg) & ~clear) | set));
}

void sdio_controller_init(void)
{
    // Reset (mirrors the DSi system software / DSWiFi sequence)
    mask16(SDIO_IRQ32, 0x0800, 0x0000);
    mask16(SDIO_IRQ32, 0x1000, 0x0000);
    mask16(SDIO_IRQ32, 0x0000, 0x0402);
    mask16(SDIO_DATA16_CNT, 0x0022, 0x0002);
    mask16(SDIO_DATA16_CNT, 0x0020, 0x0000);
    wr16(SDIO_DATA32_BLK_LEN, SDIO_BLOCK_SIZE);
    wr16(SDIO_DATA32_BLK_CNT, 1);
    mask16(SDIO_RESET, 0x0003, 0x0000);
    mask16(SDIO_RESET, 0x0000, 0x0003);
    wr32(SDIO_IRQ_MASK, 0xFFFFFFFF);
    mask16(0x0FC, 0x0000, 0x00DB);
    mask16(0x0FE, 0x0000, 0x00DB);
    mask16(SDIO_PORT_SEL, 0x0003, 0);
    wr16(SDIO_CLK_CNT, 0x0020);
    wr16(SDIO_CARD_OPT, 0x40EE);
    mask16(SDIO_IRQ32, 0x8000, 0x0000);
    mask16(SDIO_IRQ32, 0x0000, 0x0100);
    mask16(SDIO_IRQ32, 0x0100, 0x0000);
    mask16(SDIO_PORT_SEL, 0x0003, 0);
    wr16(SDIO_DATA16_BLK_LEN, SDIO_BLOCK_SIZE);
    wr16(SDIO_STOP, 0x0100);
}

void sdio_set_clock(u16 div)
{
    mask16(SDIO_CLK_CNT, 0x100, 0);
    mask16(SDIO_CLK_CNT, 0x2FF, (u16)(div & 0x2FF));
    mask16(SDIO_CLK_CNT, 0x0, 0x100);
}

void sdio_select(sdio_ctx *ctx)
{
    mask16(SDIO_PORT_SEL, 0x0003, ctx->port);
    sdio_set_clock(ctx->clk_div);
    if (ctx->bus_width == 4)
        mask16(SDIO_CARD_OPT, 1u << 15, 0);
    else
        mask16(SDIO_CARD_OPT, 0, 1u << 15);
}

void sdio_stop(void)
{
    wr16(SDIO_STOP, 0x100);
}

// Without this, the controller would stay busy with a command that the card did not
// finish, and all following ones would fail.
static void restart_controller(sdio_ctx *ctx)
{
    sdio_controller_init();
    sdio_select(ctx);
}

// cmd: TMIO command word (index | response type | data flags)
// For data commands `buf` must be 4-byte aligned and `len` a multiple of the
// block size (or the byte count for single-block CMD53 byte mode).
int sdio_command(sdio_ctx *ctx, u16 cmd, u32 arg, void *buf, u32 len,
                 u16 blk_size)
{
    const bool has_resp = ((cmd >> 8) & 7) != SDIO_RESP_NONE;
    const bool data = (cmd & SDIO_CMD_DATA) != 0;
    const bool rd = (cmd & SDIO_CMD_READ) != 0;
    const bool multi = (cmd & SDIO_CMD_MULTI) != 0;
    u16 need = 0;
    u32 *p = buf;
    u32 remain = len;
    u32 chunk = blk_size;

    if (has_resp)
        need |= SDIO_STAT0_CMDRESPEND;
    if (data)
        need |= SDIO_STAT0_DATAEND;
    if (data && (((u32)buf & 3) || !blk_size))
        return -1;

    ctx->status = 0;

    u32 timeout = TIMEOUT_LOOPS;
    while (rd16(SDIO_IRQ_STAT1) & SDIO_STAT1_CMD_BUSY)
    {
        if (--timeout == 0)
        {
            ctx->status |= SDIO_STATUS_ERROR;
            restart_controller(ctx);
            return -1;
        }
    }

    wr16(SDIO_IRQ_STAT0, 0);
    wr16(SDIO_IRQ_STAT1, 0);
    // Disable FIFO IRQ sources and clear the 32-bit FIFO.
    mask16(SDIO_IRQ32, 0x1800, 0x0400);

    wr16(SDIO_CMD_PARAM0, (u16)arg);
    wr16(SDIO_CMD_PARAM1, (u16)(arg >> 16));

    if (data)
    {
        u16 count = multi ? (u16)(len / blk_size) : 1;
        wr16(SDIO_DATA16_BLK_LEN, blk_size);
        wr16(SDIO_DATA16_BLK_CNT, count);
        wr16(SDIO_DATA32_BLK_LEN, blk_size);
        wr16(SDIO_DATA32_BLK_CNT, count);
        wr16(SDIO_DATA16_CNT, 0x0002); // use 32-bit FIFO
        mask16(SDIO_IRQ32, 0x0000, 0x0002);
        if (!multi)
            chunk = len;
    }

    wr16(SDIO_CMD, cmd);

    timeout = TIMEOUT_LOOPS;
    for (;;)
    {
        u16 stat1 = rd16(SDIO_IRQ_STAT1);
        u16 ctl32 = rd16(SDIO_IRQ32);

        if (data && rd && remain && (ctl32 & 0x0100))
        {
            // RX FIFO holds one block
            u32 n = (chunk + 3) / 4;
            for (u32 i = 0; i < n; i++)
                *p++ = rd32(SDIO_DATA32_FIFO);
            remain = remain > chunk ? remain - chunk : 0;
            timeout = TIMEOUT_LOOPS;
        }

        if (data && !rd && remain && !(ctl32 & 0x0200))
        {
            // TX FIFO empty: push one block
            u32 n = (chunk + 3) / 4;
            for (u32 i = 0; i < n; i++)
                wr32(SDIO_DATA32_FIFO, *p++);
            remain = remain > chunk ? remain - chunk : 0;
            timeout = TIMEOUT_LOOPS;
        }

        if (stat1 & SDIO_STAT1_ERR_MASK)
        {
            ctx->status |= SDIO_STATUS_ERROR;
            break;
        }

        if (!(stat1 & SDIO_STAT1_CMD_BUSY))
        {
            u16 stat0 = rd16(SDIO_IRQ_STAT0);
            if (stat0 & SDIO_STAT0_CMDRESPEND)
                ctx->status |= SDIO_STATUS_RESP;
            if (stat0 & SDIO_STAT0_DATAEND)
                ctx->status |= SDIO_STATUS_DATAEND;
            if ((stat0 & need) == need && remain == 0)
                break;
        }

        if (--timeout == 0)
        {
            ctx->status |= SDIO_STATUS_ERROR;
            restart_controller(ctx);
            return -1;
        }
    }

    wr16(SDIO_IRQ_STAT0, 0);
    wr16(SDIO_IRQ_STAT1, 0);

    if (data)
        mask16(SDIO_IRQ32, 0x0000, 0x0400); // clear FIFO (stay in 32-bit mode)

    if (has_resp)
    {
        ctx->resp = (u32)rd16(SDIO_RESP0) | ((u32)rd16(SDIO_RESP0 + 2) << 16);
    }

    return (ctx->status & SDIO_STATUS_ERROR) ? -1 : 0;
}

// Waits for the response to a command without data.
static bool wait_response(void)
{
    for (u32 timeout = TIMEOUT_LOOPS; timeout != 0; timeout--)
    {
        const u16 stat1 = rd16(SDIO_IRQ_STAT1);
        if (stat1 & SDIO_STAT1_ERR_MASK)
            return false;
        if (!(stat1 & SDIO_STAT1_CMD_BUSY) &&
            (rd16(SDIO_IRQ_STAT0) & SDIO_STAT0_CMDRESPEND))
            return true;
    }
    return false;
}

int sdio_command_twice(u16 cmd, u32 arg1, u32 arg2)
{
    for (u32 timeout = TIMEOUT_LOOPS; rd16(SDIO_IRQ_STAT1) & SDIO_STAT1_CMD_BUSY;)
    {
        if (--timeout == 0)
            return -1;
    }
    wr16(SDIO_IRQ_STAT0, 0);
    wr16(SDIO_IRQ_STAT1, 0);
    wr16(SDIO_CMD_PARAM0, (u16)arg1);
    wr16(SDIO_CMD_PARAM1, (u16)(arg1 >> 16));
    wr16(SDIO_CMD, cmd);
    const bool first = wait_response();
    wr16(SDIO_IRQ_STAT0, 0);
    wr16(SDIO_IRQ_STAT1, 0);
    wr16(SDIO_CMD_PARAM0, (u16)arg2);
    wr16(SDIO_CMD, cmd);
    const bool second = wait_response();
    wr16(SDIO_IRQ_STAT0, 0);
    wr16(SDIO_IRQ_STAT1, 0);
    return first && second ? 0 : -1;
}
