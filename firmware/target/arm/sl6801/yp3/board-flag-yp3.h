/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The flag that names a player's model, written by an installer (rockslop)
 * when the stock firmware names one model or its user picked one: in a
 * sector outside every image, 0x24 bytes, little-endian: "RSLPFLAG", u16
 * version 1, u8 how the model was chosen, a spare byte, u32 the stock
 * partition table's FIRM length when it was written, the model's id (16
 * bytes ASCII, NUL-padded), then the CRC-32 of the 0x20 bytes before it.
 * Ignored when the table's FIRM length has changed since (stock
 * reinstalled) or the id isn't one the reader knows. */
#ifndef BOARD_FLAG_YP3_H
#define BOARD_FLAG_YP3_H

#include <stdint.h>

struct board_flag {
    const char *ignored;    /* NULL: in use; else why not ("none": no flag) */
    unsigned version;
    unsigned how;           /* 1 stock build, 2 key test, 3 app pick, 4 CLI */
    uint32_t firm_len;      /* the table's FIRM length when written */
    char id[17];
};

#endif

/* The reader, for the one file that defines BOARD_FLAG, the sector's address
 * in the XIP window, and flag_ids[] of { char id[16]; ... board; } first */
#ifdef BOARD_FLAG
#include <string.h>
#include "crc32.h"

#define BOARD_FLAG_SIZE     0x24u
#define BOARD_FLAG_VERSION  1u
#define BOARD_FLAG_HOW_STOCK 1u     /* "how": a stock build it knows names it */

static uint32_t le32(const uint8_t *p)
{
    return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

/* The flag as the flash holds it (*F), and its board for a table holding
 * FIRM length LEN, or -1. */
static int board_flag(uint32_t len, struct board_flag *f)
{
    uint8_t b[BOARD_FLAG_SIZE];
    int board = -1;
    for (unsigned i = 0; i < BOARD_FLAG_SIZE; i++)
        b[i] = BOARD_FLAG[i];
    memset(f, 0, sizeof *f);
    if (memcmp(b, "RSLPFLAG", 8)) {
        f->ignored = "none";
        return -1;
    }
    f->version = b[8] | b[9] << 8;
    f->how = b[0x0a];
    f->firm_len = le32(b + 0x0c);
    if (f->version != BOARD_FLAG_VERSION)
        f->ignored = "version";
    else if (le32(b + 0x20) != ~crc_32r(b, 0x20, ~0u))
        f->ignored = "CRC";
    else if (f->firm_len != len)
        f->ignored = "FIRM length";
    else {
        f->ignored = "id";
        for (unsigned i = 0; i < ARRAYLEN(flag_ids); i++)
            if (!memcmp(b + 0x10, flag_ids[i].id, sizeof flag_ids[i].id)) {
                f->ignored = NULL;
                board = flag_ids[i].board;
            }
    }
    for (unsigned i = 0; i < sizeof f->id - 1 && b[0x10 + i]; i++)
        f->id[i] = b[0x10 + i] >= 0x20 && b[0x10 + i] < 0x7f ? b[0x10 + i] : '?';
    return board;
}
#endif
