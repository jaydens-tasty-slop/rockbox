/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Data of the stock firmware that stays in NOR beside our image: files in
 * its file store and its settings (the target's LARK_STOCK_*). Layouts as
 * found in the TS17's NOR.
 *
 * NOT FROM A DATASHEET: the layouts, the scrambler's tables and the
 * settings' format come from analysis of the stock firmware and its NOR
 * (L-F-0012 to L-F-0014 on the TS28's), checked against both players'.
 *
 * The CPU reads NOR through XIP, which descrambles each aligned 32-byte
 * line. The file store is stored scrambled, so it reads plain. The
 * settings are stored plain, so what XIP returns for them is run through
 * the scrambler's other direction to get the stored bytes back.
 */
#include "config.h"
#include "system.h"
#include <string.h>
#include "stockfs-lark.h"

/* The file store: 32-byte entries from the start. The first names the
 * store and holds the number of entries (itself included) as its offset. */
struct sdfs_entry {
    char name[12];          /* NUL-padded unless all 12 are used */
    uint32_t offset;        /* from the store's start */
    uint32_t size;
    uint32_t unused[2];
    uint32_t sum;           /* not checked */
};

#define SDFS_MAX_ENTRIES 256

const void *lark_stock_file(const char *name, uint32_t *size)
{
    const struct sdfs_entry *e = lark_nor_window(LARK_STOCK_SDFS, sizeof *e);
    size_t len = strlen(name);
    if (!e || memcmp(e->name, "sdfs.bin", 9) || len > sizeof e->name)
        return NULL;

    uint32_t count = MIN(e->offset, SDFS_MAX_ENTRIES);
    for (uint32_t i = 1; i < count; i++) {
        const struct sdfs_entry *f = lark_nor_window(
            LARK_STOCK_SDFS + i * sizeof *f, sizeof *f);
        if (!f)
            break;
        if (memcmp(f->name, name, len) ||
            (len < sizeof f->name && f->name[len]))
            continue;
        const void *p = lark_nor_window(LARK_STOCK_SDFS + f->offset, f->size);
        if (p)
            *size = f->size;
        return p;
    }
    return NULL;
}

/* The scrambler, per 32-byte line: byte b of a line is stored as data ^
 * mask[b]; the mask starts as RDM_K, and when stored byte b has odd parity
 * in bits 5:2, RDM_G[j - b] is xored into mask[j] for every j > b. */
#define RDM_LINE 32

static const uint8_t rdm_k[RDM_LINE] = {
    0xce, 0xb9, 0xb0, 0xb3, 0x86, 0x6b, 0xd0, 0x75,
    0x9d, 0x1e, 0xda, 0x96, 0xbc, 0x5c, 0xeb, 0xb5,
    0x1f, 0x5a, 0x63, 0x13, 0x70, 0x06, 0xdc, 0x28,
    0xc1, 0xc6, 0x98, 0x24, 0x6c, 0xa8, 0xc3, 0xc2,
};

static const uint8_t rdm_g[RDM_LINE] = {
    0x00, 0x02, 0x87, 0x8b, 0x10, 0x60, 0x06, 0x0d,
    0x1e, 0x7f, 0xbc, 0x7c, 0xbf, 0xfc, 0x3e, 0xf9,
    0x15, 0x2a, 0x93, 0xa0, 0x63, 0x45, 0xaa, 0x71,
    0x42, 0xc6, 0x2c, 0xbf, 0xff, 0x1f, 0x4d, 0x88,
};

static bool odd_parity(uint8_t v)
{
    v ^= v >> 4;
    v ^= v >> 2;
    v ^= v >> 1;
    return v & 1;
}

/* The bytes stored at OFFSET, of an area stored plain */
static bool read_stored(uint32_t offset, void *buf, size_t len)
{
    uint8_t *out = buf;
    while (len) {
        uint32_t line = offset & ~(RDM_LINE - 1), skip = offset - line;
        const uint8_t *x = lark_nor_window(line, RDM_LINE);
        if (!x)
            return false;
        uint8_t mask[RDM_LINE], cell[RDM_LINE];
        memcpy(mask, rdm_k, RDM_LINE);
        for (int b = 0; b < RDM_LINE; b++) {
            cell[b] = x[b] ^ mask[b];
            if (odd_parity(cell[b] & 0x3c))
                for (int j = b + 1; j < RDM_LINE; j++)
                    mask[j] ^= rdm_g[j - b];
        }
        size_t n = MIN(len, RDM_LINE - skip);
        memcpy(out, cell + skip, n);
        out += n;
        offset += n;
        len -= n;
    }
    return true;
}

/* Settings: each partition holds 4 KiB segments, of which the valid one
 * with the highest sequence number is live. Segment header (16 bytes):
 * "NVSR", +5 crc8 of +6..+15, +8 sequence. Items follow, each at a 16-byte
 * boundary: 0x49, state (0xff live), crc8 of +3..+7 then name and value,
 * name hash, 0, name size (with its NUL), u16 value size, then the name
 * and the value. crc8: reflected polynomial 0x8c, from 0. */
#define NV_SEGMENT  0x1000
#define NV_HEADER   16
#define NV_ITEM     0x49
#define NV_LIVE     0xff
#define NV_NAME_MAX 32

static const struct { uint32_t offset, size; } nv_parts[] = {
    { LARK_STOCK_NVRAM_USER,   0x2000 },
    { LARK_STOCK_NVRAM_FAC_RW, 0x2000 },
    { LARK_STOCK_NVRAM_FAC,    0x1000 },
};

static uint8_t crc8(uint8_t crc, const uint8_t *p, size_t len)
{
    while (len--) {
        crc ^= *p++;
        for (int i = 0; i < 8; i++)
            crc = crc & 1 ? (crc >> 1) ^ 0x8c : crc >> 1;
    }
    return crc;
}

/* The segment with the highest sequence number is the live one. Nothing
 * writes these settings while Rockbox runs, so the 8-bit sequence's wrap
 * is not handled. */
static uint32_t live_segment(uint32_t part, uint32_t size)
{
    uint32_t live = 0;
    int seq = -1;
    for (uint32_t seg = part; seg < part + size; seg += NV_SEGMENT) {
        uint8_t h[NV_HEADER];
        if (read_stored(seg, h, sizeof h) && !memcmp(h, "NVSR", 4) &&
            crc8(0, h + 6, NV_HEADER - 6) == h[5] && h[8] > seq) {
            seq = h[8];
            live = seg;
        }
    }
    return live;
}

int lark_stock_setting(const char *name, void *buf, int size)
{
    size_t name_size = strlen(name) + 1;
    if (name_size > NV_NAME_MAX)
        return -1;

    for (size_t i = 0; i < ARRAYLEN(nv_parts); i++) {
        uint32_t seg = live_segment(nv_parts[i].offset, nv_parts[i].size);
        if (!seg)
            continue;
        uint32_t end = seg + NV_SEGMENT, pos = seg + NV_HEADER;
        uint8_t h[8], n[NV_NAME_MAX];
        while (pos + sizeof h <= end && read_stored(pos, h, sizeof h) &&
               h[0] == NV_ITEM) {
            uint32_t value_size = h[6] | h[7] << 8;
            uint32_t next = pos + ((sizeof h + h[5] + value_size + 15) & ~15u);
            if (next > end)
                break;
            if (h[1] == NV_LIVE && h[5] == name_size &&
                read_stored(pos + sizeof h, n, name_size) &&
                !memcmp(n, name, name_size)) {
                /* the value goes to BUF in pieces for the crc */
                uint8_t crc = crc8(crc8(0, h + 3, 5), n, name_size);
                uint32_t at = pos + sizeof h + name_size;
                uint32_t done = 0;
                while (done < value_size) {
                    uint8_t piece[16];
                    uint32_t k = MIN(sizeof piece, value_size - done);
                    if (!read_stored(at + done, piece, k))
                        break;
                    crc = crc8(crc, piece, k);
                    if ((int)done < size)
                        memcpy((uint8_t *)buf + done, piece,
                               MIN(k, (uint32_t)size - done));
                    done += k;
                }
                if (done == value_size && crc == h[2])
                    return value_size;
            }
            pos = next;
        }
    }
    return -1;
}
