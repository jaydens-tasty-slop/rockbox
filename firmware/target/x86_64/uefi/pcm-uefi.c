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
#include "kernel.h"
#include "audio.h"
#include "audiohw.h"
#include "pcm.h"
#include "pcm-internal.h"
#include "pcm_sampr.h"
#include "pcm_sink.h"
#include "hda.h"
#include <string.h>

/* The HDA stream plays a small cyclic buffer split into segments. There is
 * no interrupt to tell us when a segment is done (the firmware owns them),
 * so the kernel tick polls the DMA position and refills each segment the
 * hardware has moved past with data pulled from the PCM layer. */

#define NUM_SEGS        4
#define SEG_FRAMES      2048        /* ~46ms at 44.1kHz */
#define SEG_BYTES       (SEG_FRAMES * PCM_SAMPLE_SIZE)

static uint8_t ring[NUM_SEGS * SEG_BYTES] __attribute__((aligned(128)));

static bool hda_ok;
static bool playing;
static int play_lock;
static bool fill_pending;
static unsigned next_fill;          /* next segment to refill */
static unsigned sample_rate = 44100;

/* Remainder of the chunk handed to us by the PCM layer */
static const uint8_t *src_addr;
static size_t src_size;

static void fill_segment(unsigned seg)
{
    uint8_t *dst = ring + seg * SEG_BYTES;
    size_t left = SEG_BYTES;

    while (left > 0)
    {
        if (src_size == 0)
        {
            const void *addr;
            size_t size;
            if (!playing ||
                !pcm_play_dma_complete_callback(PCM_DMAST_OK, &addr, &size))
                break;
            src_addr = addr;
            src_size = size;
            /* As far as the PCM layer is concerned, this chunk is now
             * playing; this lets it prepare the next one. */
            pcm_play_dma_status_callback(PCM_DMAST_STARTED);
            continue;
        }

        size_t n = MIN(left, src_size);
        memcpy(dst, src_addr, n);
        dst += n;
        left -= n;
        src_addr += n;
        src_size -= n;
    }

    /* Out of data: play silence until we are stopped */
    if (left > 0)
        memset(dst, 0, left);
}

static void refill(void)
{
    unsigned cur = hda_position() / SEG_BYTES;

    if (cur >= NUM_SEGS)
        return;

    while (next_fill != cur && playing)
    {
        fill_segment(next_fill);
        next_fill = (next_fill + 1) % NUM_SEGS;
    }
}

/* Tick task: runs at HZ in the tick context */
static void pcm_tick(void)
{
    if (!playing)
        return;

    if (play_lock)
        fill_pending = true;
    else
        refill();
}

static void sink_dma_init(void)
{
    hda_ok = hda_init();
    uefi_serial_puts("pcm: ");
    uefi_serial_puts(hda_describe());
    uefi_serial_puts("\n");

    audiohw_preinit();
    tick_add_task(pcm_tick);
}

static void sink_set_freq(uint16_t freq)
{
    sample_rate = hw_freq_sampr[freq];
    audiohw_set_frequency(freq);
}

static void sink_dma_start(const void *addr, size_t size)
{
    if (!hda_ok)
        return;

    src_addr = addr;
    src_size = size;
    playing = true;
    fill_pending = false;
    pcm_play_dma_status_callback(PCM_DMAST_STARTED);

    for (unsigned i = 0; i < NUM_SEGS; i++)
        fill_segment(i);
    next_fill = 0;

    hda_start(ring, sizeof(ring), NUM_SEGS, sample_rate);
}

static void sink_dma_stop(void)
{
    playing = false;
    hda_stop();
    src_size = 0;
}

static void sink_lock(void)
{
    int oldlevel = disable_irq_save();
    ++play_lock;
    restore_irq(oldlevel);
}

static void sink_unlock(void)
{
    int oldlevel = disable_irq_save();
    if (--play_lock == 0 && fill_pending)
    {
        fill_pending = false;
        refill();
    }
    restore_irq(oldlevel);
}

struct pcm_sink builtin_pcm_sink = {
    .caps = {
        .samprs       = hw_freq_sampr,
        .num_samprs   = HW_NUM_FREQ,
        .default_freq = HW_FREQ_DEFAULT,
        .volume_type  = PCM_NATIVE_VOLUME_TYPE,
    },
    .ops = {
        .init     = sink_dma_init,
        .postinit = audiohw_postinit,
        .set_freq = sink_set_freq,
        .lock     = sink_lock,
        .unlock   = sink_unlock,
        .play     = sink_dma_start,
        .stop     = sink_dma_stop,
    },
};
