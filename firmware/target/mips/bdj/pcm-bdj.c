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
#include "syscall-bdj.h"

/* The Java side owns a ring buffer that it cuts into sound clips. The kernel
 * tick keeps it filled with what the PCM layer hands over. */

/* The ring holds about a second. Filling it at once would empty Rockbox's own
 * PCM buffer when a track starts, and the mixer would pad the rest with
 * silence. So data is taken at up to twice the speed it plays at. */
#define BYTES_PER_TICK  (HW_SAMPR_DEFAULT / HZ * 4)
#define BUDGET_PER_TICK (2 * BYTES_PER_TICK)
#define BUDGET_MAX      (HZ / 4 * BYTES_PER_TICK)

static bool playing;
static size_t budget; /* bytes that may be taken now */
static bool asking_for_more;
static int play_lock;
static bool fill_pending;

/* What is left of the chunk handed over by the PCM layer */
static const uint8_t *src_addr;
static size_t src_size;

static void fill_ring(void)
{
    while (playing && budget > 0)
    {
        if (src_size == 0)
        {
            const void *addr;
            size_t size;
            asking_for_more = true;
            bool more = pcm_play_dma_complete_callback(PCM_DMAST_OK, &addr, &size);
            asking_for_more = false;
            if (!more)
                return;
            src_addr = addr;
            src_size = size;
            /* This chunk counts as playing now, so the next is prepared */
            pcm_play_dma_status_callback(PCM_DMAST_STARTED);
        }

        int accepted = bdj_syscall(BDJ_PCM_WRITE, BDJ_PTR(src_addr),
                                   MIN(src_size, budget), 0);
        if (accepted <= 0)
            return;
        src_addr += accepted;
        src_size -= accepted;
        budget -= accepted;
    }
}

static void pcm_tick(void)
{
    if (!playing)
        return;

    budget = MIN(budget + BUDGET_PER_TICK, BUDGET_MAX);

    if (play_lock)
        fill_pending = true;
    else
        fill_ring();
}

static void sink_dma_init(void)
{
    audiohw_preinit();
    tick_add_task(pcm_tick);
}

static void sink_set_freq(uint16_t freq)
{
    audiohw_set_frequency(freq);
}

static void sink_dma_start(const void *addr, size_t size)
{
    src_addr = addr;
    src_size = size;
    playing = true;
    fill_pending = false;
    budget = BUDGET_MAX;
    pcm_play_dma_status_callback(PCM_DMAST_STARTED);
    bdj_syscall(BDJ_PCM_CTL, BDJ_PCM_START, 0, 0);
    fill_ring();
}

static void sink_dma_stop(void)
{
    playing = false;
    src_size = 0;
    /* The PCM layer also stops when it has no more data. There may be a second
     * of sound in the ring then: let it play to its end. */
    if (!asking_for_more)
        bdj_syscall(BDJ_PCM_CTL, BDJ_PCM_STOP, 0, 0);
}

static void sink_lock(void)
{
    ++play_lock;
}

static void sink_unlock(void)
{
    if (--play_lock == 0 && fill_pending)
    {
        fill_pending = false;
        fill_ring();
    }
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
