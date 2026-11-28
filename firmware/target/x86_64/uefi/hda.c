/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 The Rockbox Project
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/

#include "config.h"
#include "system.h"
#include "hda.h"
#include <stdio.h>
#include <string.h>

/* Report progress over the serial port */
#define logf(...) uefi_serial_printf(__VA_ARGS__), uefi_serial_puts("\n")

/* --- PCI configuration space, legacy mechanism #1 --- */

static inline void outl(uint16_t port, uint32_t val)
{
    asm volatile ("outl %0, %1" : : "a" (val), "Nd" (port));
}

static inline uint32_t inl(uint16_t port)
{
    uint32_t val;
    asm volatile ("inl %1, %0" : "=a" (val) : "Nd" (port));
    return val;
}

static uint32_t pci_read(int bus, int dev, int fn, int reg)
{
    outl(0xcf8, 0x80000000u | (bus << 16) | (dev << 11) | (fn << 8) | (reg & 0xfc));
    return inl(0xcfc);
}

static void pci_write(int bus, int dev, int fn, int reg, uint32_t val)
{
    outl(0xcf8, 0x80000000u | (bus << 16) | (dev << 11) | (fn << 8) | (reg & 0xfc));
    outl(0xcfc, val);
}

/* --- Controller registers --- */

#define GCAP        0x00
#define GCTL        0x08
#define STATESTS    0x0e
#define INTCTL      0x20
#define CORBLBASE   0x40
#define CORBUBASE   0x44
#define CORBWP      0x48
#define CORBRP      0x4a
#define CORBCTL     0x4c
#define CORBSIZE    0x4e
#define RIRBLBASE   0x50
#define RIRBUBASE   0x54
#define RIRBWP      0x58
#define RINTCNT     0x5a
#define RIRBCTL     0x5c
#define RIRBSTS     0x5d
#define RIRBSIZE    0x5e

/* Stream descriptor registers, relative to the descriptor base */
#define SD_CTL0     0x00
#define SD_CTL2     0x02
#define SD_STS      0x03
#define SD_LPIB     0x04
#define SD_CBL      0x08
#define SD_LVI      0x0c
#define SD_FMT      0x12
#define SD_BDPL     0x18
#define SD_BDPU     0x1c

#define SD_CTL_SRST 0x01
#define SD_CTL_RUN  0x02

#define STREAM_TAG  1

static volatile uint8_t *mmio;
static unsigned out_sd;         /* register offset of output stream 0 */

static inline uint8_t  rd8(unsigned r)  { return *(volatile uint8_t  *)(mmio + r); }
static inline uint16_t rd16(unsigned r) { return *(volatile uint16_t *)(mmio + r); }
static inline uint32_t rd32(unsigned r) { return *(volatile uint32_t *)(mmio + r); }
static inline void wr8(unsigned r, uint8_t v)   { *(volatile uint8_t  *)(mmio + r) = v; }
static inline void wr16(unsigned r, uint16_t v) { *(volatile uint16_t *)(mmio + r) = v; }
static inline void wr32(unsigned r, uint32_t v) { *(volatile uint32_t *)(mmio + r) = v; }

/* Wait up to 'us' microseconds for (reg & mask) == val */
static bool wait8(unsigned reg, uint8_t mask, uint8_t val, unsigned us)
{
    for (unsigned i = 0; i < us; i += 10)
    {
        if ((rd8(reg) & mask) == val)
            return true;
        udelay(10);
    }
    return (rd8(reg) & mask) == val;
}

/* --- Command ring buffers --- */

#define CORB_ENTRIES 256
#define RIRB_ENTRIES 256

static uint32_t corb[CORB_ENTRIES] __attribute__((aligned(128)));
static uint64_t rirb[RIRB_ENTRIES] __attribute__((aligned(128)));
static unsigned rirb_rp;
static int codec_addr = -1;

static bool rings_init(void)
{
    uint64_t corb_pa = (uintptr_t)corb, rirb_pa = (uintptr_t)rirb;

    /* Stop both rings */
    wr8(CORBCTL, 0);
    wr8(RIRBCTL, 0);
    if (!wait8(CORBCTL, 0x02, 0, 1000) || !wait8(RIRBCTL, 0x02, 0, 1000))
        return false;

    wr32(CORBLBASE, (uint32_t)corb_pa);
    wr32(CORBUBASE, (uint32_t)(corb_pa >> 32));
    wr8(CORBSIZE, 0x02);                /* 256 entries */

    /* Reset the read pointer; some controllers never read back the bit */
    wr16(CORBRP, 0x8000);
    for (int i = 0; i < 100 && !(rd16(CORBRP) & 0x8000); i++)
        udelay(10);
    wr16(CORBRP, 0);
    for (int i = 0; i < 100 && (rd16(CORBRP) & 0x8000); i++)
        udelay(10);
    wr16(CORBWP, 0);

    wr32(RIRBLBASE, (uint32_t)rirb_pa);
    wr32(RIRBUBASE, (uint32_t)(rirb_pa >> 32));
    wr8(RIRBSIZE, 0x02);
    wr16(RIRBWP, 0x8000);               /* reset write pointer */
    wr16(RINTCNT, 1);
    rirb_rp = 0;

    /* The response interrupt flag is set (and must be cleared) after each
     * response, otherwise some controllers stop after RINTCNT responses.
     * INTCTL stays clear, so no interrupt is actually raised. */
    wr8(CORBCTL, 0x02);                 /* DMA run */
    wr8(RIRBCTL, 0x03);                 /* DMA run, response interrupt flag */
    return true;
}

static bool codec_cmd(int nid, uint32_t verb, uint32_t *resp)
{
    unsigned wp = (rd16(CORBWP) + 1) % CORB_ENTRIES;

    corb[wp] = ((uint32_t)codec_addr << 28) | ((uint32_t)nid << 20) | verb;
    wr16(CORBWP, wp);

    for (int i = 0; i < 1000; i++)
    {
        unsigned hw_wp = rd16(RIRBWP) & 0xff;
        if (hw_wp != rirb_rp)
        {
            rirb_rp = (rirb_rp + 1) % RIRB_ENTRIES;
            wr8(RIRBSTS, 0x05);         /* clear status */
            if (resp)
                *resp = (uint32_t)rirb[rirb_rp];
            return true;
        }
        udelay(10);
    }

    logf("hda: timeout nid %d verb %x", nid, (unsigned)verb);
    return false;
}

static uint32_t verb_get(int nid, unsigned verb12, unsigned payload)
{
    uint32_t resp = 0;
    codec_cmd(nid, (verb12 << 8) | payload, &resp);
    return resp;
}

static void verb_set(int nid, unsigned verb12, unsigned payload)
{
    codec_cmd(nid, (verb12 << 8) | (payload & 0xff), NULL);
}

static void verb_set16(int nid, unsigned verb4, unsigned payload)
{
    codec_cmd(nid, (verb4 << 16) | (payload & 0xffff), NULL);
}

#define VERB_GET_PARAM          0xf00
#define VERB_GET_CONN_LIST      0xf02
#define VERB_GET_CONFIG_DEFAULT 0xf1c
#define VERB_SET_CONN_SELECT    0x701
#define VERB_SET_POWER_STATE    0x705
#define VERB_SET_STREAM_CHANNEL 0x706
#define VERB_SET_PIN_CONTROL    0x707
#define VERB_SET_EAPD           0x70c
#define VERB_SET_FORMAT         0x2     /* 4-bit verb */
#define VERB_SET_AMP            0x3     /* 4-bit verb */

#define PARAM_VENDOR_ID         0x00
#define PARAM_NODE_COUNT        0x04
#define PARAM_FG_TYPE           0x05
#define PARAM_WIDGET_CAPS       0x09
#define PARAM_PIN_CAPS          0x0c
#define PARAM_IN_AMP_CAPS       0x0d
#define PARAM_CONN_LIST_LEN     0x0e
#define PARAM_OUT_AMP_CAPS      0x12

#define WCAP_TYPE(c)            (((c) >> 20) & 0xf)
#define WCAP_IN_AMP             (1 << 1)
#define WCAP_OUT_AMP            (1 << 2)
#define WCAP_AMP_OVERRIDE       (1 << 3)
#define WCAP_CONN_LIST          (1 << 8)

#define WTYPE_DAC               0x0
#define WTYPE_MIXER             0x2
#define WTYPE_SELECTOR          0x3
#define WTYPE_PIN               0x4

#define PINCAP_OUT              (1 << 4)
#define PINCAP_HP               (1 << 3)
#define PINCAP_EAPD             (1 << 16)

/* --- Codec graph --- */

#define MAX_NODES 128

static int afg_nid;
static int afg_amp_out_caps, afg_amp_in_caps;
static int node_start, node_count;
static uint32_t wcaps[MAX_NODES];
static int dac_nid = -1;
static int num_pins_routed;
static char description[96];

static int get_conn_list(int nid, uint8_t *list, int max)
{
    uint32_t len = verb_get(nid, VERB_GET_PARAM, PARAM_CONN_LIST_LEN);
    int n = len & 0x7f;

    if (len & 0x80)                     /* long form: 2 entries per word */
    {
        for (int i = 0; i < n && i < max; i += 2)
        {
            uint32_t r = verb_get(nid, VERB_GET_CONN_LIST, i);
            list[i] = r & 0xff;
            if (i + 1 < max)
                list[i + 1] = (r >> 16) & 0xff;
        }
    }
    else                                /* short form: 4 entries per word */
    {
        for (int i = 0; i < n && i < max; i += 4)
        {
            uint32_t r = verb_get(nid, VERB_GET_CONN_LIST, i);
            for (int j = 0; j < 4 && i + j < max; j++)
                list[i + j] = (r >> (8 * j)) & 0xff;
        }
    }

    return MIN(n, max);
}

static uint32_t node_caps(int nid)
{
    if (nid < node_start || nid >= node_start + node_count ||
        nid - node_start >= MAX_NODES)
        return 0;
    return wcaps[nid - node_start];
}

/* Unmute a node's output amp at 0dB, and its input amp for 'index' */
static void unmute(int nid, int index)
{
    uint32_t caps = node_caps(nid);

    if (caps & WCAP_OUT_AMP)
    {
        uint32_t acaps = (caps & WCAP_AMP_OVERRIDE)
            ? verb_get(nid, VERB_GET_PARAM, PARAM_OUT_AMP_CAPS)
            : (uint32_t)afg_amp_out_caps;
        unsigned gain = acaps & 0x7f;   /* offset = 0dB step */
        verb_set16(nid, VERB_SET_AMP, 0xb000 | gain);
    }

    if ((caps & WCAP_IN_AMP) && index >= 0)
    {
        uint32_t acaps = (caps & WCAP_AMP_OVERRIDE)
            ? verb_get(nid, VERB_GET_PARAM, PARAM_IN_AMP_CAPS)
            : (uint32_t)afg_amp_in_caps;
        unsigned gain = acaps & 0x7f;
        verb_set16(nid, VERB_SET_AMP, 0x7000 | (index << 8) | gain);
    }
}

/* Depth-first search from 'nid' towards a DAC. When 'want_dac' >= 0 only
 * that DAC is accepted. Selects and unmutes the path on success. */
static int route_to_dac(int nid, int depth, int want_dac)
{
    uint32_t caps = node_caps(nid);
    int type = WCAP_TYPE(caps);

    if (type == WTYPE_DAC)
    {
        if (want_dac >= 0 && nid != want_dac)
            return -1;
        verb_set(nid, VERB_SET_POWER_STATE, 0);
        unmute(nid, -1);
        return nid;
    }

    if (depth > 5 || !(caps & WCAP_CONN_LIST))
        return -1;
    if (depth > 0 && type != WTYPE_MIXER && type != WTYPE_SELECTOR)
        return -1;

    uint8_t conn[32];
    int n = get_conn_list(nid, conn, 32);

    for (int i = 0; i < n; i++)
    {
        int dac = route_to_dac(conn[i], depth + 1, want_dac);
        if (dac < 0)
            continue;

        /* Mixers take all inputs; everything else selects one */
        if (type != WTYPE_MIXER)
            verb_set(nid, VERB_SET_CONN_SELECT, i);
        verb_set(nid, VERB_SET_POWER_STATE, 0);
        unmute(nid, type == WTYPE_MIXER ? i : 0);
        return dac;
    }

    return -1;
}

static void setup_output_pins(void)
{
    bool routed[MAX_NODES] = { false };

    for (int pass = 0; pass < 2; pass++)
    {
        for (int i = 0; i < node_count && i < MAX_NODES; i++)
        {
            int nid = node_start + i;
            if (WCAP_TYPE(wcaps[i]) != WTYPE_PIN || routed[i])
                continue;

            uint32_t pincaps = verb_get(nid, VERB_GET_PARAM, PARAM_PIN_CAPS);
            if (!(pincaps & PINCAP_OUT))
                continue;

            uint32_t cfg = verb_get(nid, VERB_GET_CONFIG_DEFAULT, 0);
            unsigned connectivity = cfg >> 30;
            unsigned device = (cfg >> 20) & 0xf;

            if (connectivity == 1)      /* nothing attached */
                continue;
            /* line out, speaker, headphone */
            if (device > 2)
                continue;
            /* first pass: the primary output picks the DAC */
            if (pass == 0 && dac_nid >= 0)
                continue;

            int dac = route_to_dac(nid, 0, dac_nid);
            if (dac < 0)
                continue;
            if (dac_nid < 0)
                dac_nid = dac;

            unsigned ctl = 0x40;
            if (pincaps & PINCAP_HP)
                ctl |= 0x80;
            verb_set(nid, VERB_SET_POWER_STATE, 0);
            verb_set(nid, VERB_SET_PIN_CONTROL, ctl);
            if (pincaps & PINCAP_EAPD)
                verb_set(nid, VERB_SET_EAPD, 0x02);

            routed[i] = true;
            num_pins_routed++;
            logf("hda: pin %d (dev %u) -> dac %d", nid, device, dac);
        }

        if (pass == 0 && dac_nid < 0)
            break;
    }
}

static bool codec_init(void)
{
    uint32_t vendor = verb_get(0, VERB_GET_PARAM, PARAM_VENDOR_ID);
    uint32_t nodes = verb_get(0, VERB_GET_PARAM, PARAM_NODE_COUNT);
    int fg_start = (nodes >> 16) & 0xff, fg_count = nodes & 0xff;

    afg_nid = -1;
    for (int nid = fg_start; nid < fg_start + fg_count; nid++)
    {
        if ((verb_get(nid, VERB_GET_PARAM, PARAM_FG_TYPE) & 0xff) == 0x01)
        {
            afg_nid = nid;
            break;
        }
    }
    if (afg_nid < 0)
        return false;

    verb_set(afg_nid, 0x7ff, 0);        /* function group reset */
    mdelay(10);
    verb_set(afg_nid, VERB_SET_POWER_STATE, 0);
    mdelay(10);

    afg_amp_out_caps = verb_get(afg_nid, VERB_GET_PARAM, PARAM_OUT_AMP_CAPS);
    afg_amp_in_caps = verb_get(afg_nid, VERB_GET_PARAM, PARAM_IN_AMP_CAPS);

    nodes = verb_get(afg_nid, VERB_GET_PARAM, PARAM_NODE_COUNT);
    node_start = (nodes >> 16) & 0xff;
    node_count = MIN((int)(nodes & 0xff), MAX_NODES);
    for (int i = 0; i < node_count; i++)
        wcaps[i] = verb_get(node_start + i, VERB_GET_PARAM, PARAM_WIDGET_CAPS);

    dac_nid = -1;
    num_pins_routed = 0;
    setup_output_pins();

    snprintf(description, sizeof(description),
             "codec %04x:%04x, dac %d, %d pin(s)",
             (unsigned)(vendor >> 16), (unsigned)(vendor & 0xffff),
             dac_nid, num_pins_routed);
    return dac_nid >= 0;
}

static bool controller_init(void)
{
    uint16_t gcap = rd16(GCAP);
    unsigned iss = (gcap >> 8) & 0xf, oss = (gcap >> 12) & 0xf;

    if (oss == 0)
        return false;
    out_sd = 0x80 + iss * 0x20;

    /* Stop all DMA before resetting */
    wr8(CORBCTL, 0);
    wr8(RIRBCTL, 0);
    wr8(out_sd + SD_CTL0, 0);
    wr32(INTCTL, 0);

    /* Controller reset */
    wr32(GCTL, rd32(GCTL) & ~1u);
    for (int i = 0; i < 1000 && (rd32(GCTL) & 1); i++)
        udelay(10);
    udelay(100);
    wr32(GCTL, rd32(GCTL) | 1);
    for (int i = 0; i < 1000 && !(rd32(GCTL) & 1); i++)
        udelay(10);
    if (!(rd32(GCTL) & 1))
        return false;
    mdelay(1);                          /* codecs need 521us to enumerate */

    uint16_t codecs = rd16(STATESTS);
    wr16(STATESTS, codecs);
    for (int i = 0; i < 15; i++)
    {
        if (codecs & (1 << i))
        {
            codec_addr = i;
            break;
        }
    }
    if (codec_addr < 0)
        return false;

    return rings_init();
}

bool hda_init(void)
{
    for (int bus = 0; bus < 256; bus++)
    for (int dev = 0; dev < 32; dev++)
    for (int fn = 0; fn < 8; fn++)
    {
        uint32_t id = pci_read(bus, dev, fn, 0x00);
        if ((id & 0xffff) == 0xffff)
        {
            if (fn == 0)
                break;
            continue;
        }

        uint32_t class = pci_read(bus, dev, fn, 0x08) >> 8;
        if ((class >> 8) != 0x0403)     /* multimedia, HD audio */
            continue;

        uint64_t bar = pci_read(bus, dev, fn, 0x10);
        if ((bar & 0x6) == 0x4)
            bar |= (uint64_t)pci_read(bus, dev, fn, 0x14) << 32;
        bar &= ~0xfull;
        if (!bar)
            continue;

        /* Enable memory decoding and bus mastering */
        uint32_t cmd = pci_read(bus, dev, fn, 0x04);
        pci_write(bus, dev, fn, 0x04, cmd | 0x06);

        mmio = (volatile uint8_t *)(uintptr_t)bar;
        codec_addr = -1;
        logf("hda: controller %04x:%04x at %02x:%02x.%x, bar %lx, gcap %04x",
             (unsigned)(id & 0xffff), (unsigned)(id >> 16), bus, dev, fn,
             (unsigned long)bar, rd16(GCAP));
        if (controller_init() && codec_init())
        {
            logf("hda: %04x:%04x at %02x:%02x.%x, %s",
                 (unsigned)(id & 0xffff), (unsigned)(id >> 16),
                 bus, dev, fn, description);
            return true;
        }
        mmio = NULL;

        if (fn == 0 && !(pci_read(bus, dev, fn, 0x0c) & 0x00800000))
            break;                      /* not multi-function */
    }

    snprintf(description, sizeof(description), "no HD Audio device");
    return false;
}

/* --- Output stream --- */

struct bdl_entry
{
    uint64_t addr;
    uint32_t len;
    uint32_t flags;
};

#define MAX_SEGS 32
static struct bdl_entry bdl[MAX_SEGS] __attribute__((aligned(128)));

static uint16_t stream_format(unsigned rate)
{
    /* 16 bits per sample, 2 channels; 44.1kHz base or 48kHz base */
    return (rate == 44100 ? 0x4000 : 0x0000) | (1 << 4) | 1;
}

void hda_start(void *buf, size_t size, unsigned nsegs, unsigned rate)
{
    if (!mmio || nsegs > MAX_SEGS)
        return;

    hda_stop();

    /* Reset the stream */
    wr8(out_sd + SD_CTL0, SD_CTL_SRST);
    wait8(out_sd + SD_CTL0, SD_CTL_SRST, SD_CTL_SRST, 1000);
    wr8(out_sd + SD_CTL0, 0);
    wait8(out_sd + SD_CTL0, SD_CTL_SRST, 0, 1000);

    size_t seg_size = size / nsegs;
    for (unsigned i = 0; i < nsegs; i++)
    {
        bdl[i].addr = (uintptr_t)buf + i * seg_size;
        bdl[i].len = seg_size;
        bdl[i].flags = 0;
    }

    uint16_t fmt = stream_format(rate);
    uint64_t bdl_pa = (uintptr_t)bdl;

    wr32(out_sd + SD_BDPL, (uint32_t)bdl_pa);
    wr32(out_sd + SD_BDPU, (uint32_t)(bdl_pa >> 32));
    wr32(out_sd + SD_CBL, seg_size * nsegs);
    wr16(out_sd + SD_LVI, nsegs - 1);
    wr16(out_sd + SD_FMT, fmt);
    wr8(out_sd + SD_CTL2, (rd8(out_sd + SD_CTL2) & 0x0f) | (STREAM_TAG << 4));
    wr8(out_sd + SD_STS, 0x1c);         /* clear status bits */

    verb_set16(dac_nid, VERB_SET_FORMAT, fmt);
    verb_set(dac_nid, VERB_SET_STREAM_CHANNEL, STREAM_TAG << 4);

    wr8(out_sd + SD_CTL0, SD_CTL_RUN);
}

void hda_stop(void)
{
    if (!mmio)
        return;
    wr8(out_sd + SD_CTL0, rd8(out_sd + SD_CTL0) & ~SD_CTL_RUN);
    wait8(out_sd + SD_CTL0, SD_CTL_RUN, 0, 1000);
}

uint32_t hda_position(void)
{
    return mmio ? rd32(out_sd + SD_LPIB) : 0;
}

const char *hda_describe(void)
{
    return description;
}
