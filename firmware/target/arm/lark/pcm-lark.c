/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Lark PCM playback: 16-bit stereo frames from memory to the DAC's FIFO0 by
 * DMA, one buffer per transfer; the done interrupt fetches the next. The
 * DAC's PCM buffer covers the restart.
 */
#include "config.h"
#include "system.h"
#include "pcm.h"
#include "pcm_sampr.h"
#include "pcm-internal.h"
#include "pcm_sink.h"
#include "nvic-arm.h"
#include "gpio-lark.h"
#include "dac-lark.h"
#ifdef LARK_DEV
#include "devlog.h"
#endif

#define DMA_CH      LARK_DMA_CH_PCM
#define DMA_IRQ     LARK_IRQ_DMA(DMA_CH)

static int lock_count;
static volatile bool playing;

static void dma_start(const void *addr, size_t size)
{
    commit_dcache_range(addr, size);
    LARK_DMA_SRC(DMA_CH) = lark_dma_address(addr);
    LARK_DMA_LEN(DMA_CH) = size;
    LARK_DMA_START(DMA_CH) |= LARK_DMA_GO;
}

/* Four of the 256-frame transfers both directions use, at 44.1 kHz */
#define DMA_STOP_MAX_US 25000

/* Clearing start while the channel transferred stopped the TS17's core for
 * good, about once in 400 changes of rate: that write never ended. Start
 * clears itself at the end of a transfer, so a stop waits for that and
 * leaves start alone; only a transfer past DMA_STOP_MAX_US is stopped
 * running, as before. The done interrupt the last transfer raised while
 * masked is cleared at the NVIC too, so it isn't taken for the next. */
void lark_audio_dma_stop(int ch)
{
    for (unsigned us = 0; LARK_DMA_START(ch) & LARK_DMA_GO; us += 10) {
        if (us >= DMA_STOP_MAX_US) {
            LARK_DMA_START(ch) &= ~LARK_DMA_GO;
#ifdef LARK_DEV
            static int forced;
            dev_log("dma %d: still running after %d us, stopped (%d)",
                    ch, DMA_STOP_MAX_US, ++forced);
#endif
            break;
        }
        udelay(10);
    }
    LARK_DMA_PEND = LARK_DMA_DONE(ch) | LARK_DMA_HALF(ch);
    nvic_clear_pending_irq(LARK_IRQ_DMA(ch));
}

static void dma_stop(void)
{
    lark_audio_dma_stop(DMA_CH);
}

void dma2_irq_handler(void)
{
    const void *addr;
    size_t size;

    LARK_DMA_PEND = LARK_DMA_DONE(DMA_CH) | LARK_DMA_HALF(DMA_CH);
    if (!playing)
        return;
    if (pcm_play_dma_complete_callback(PCM_DMAST_OK, &addr, &size)) {
        dma_start(addr, size);
        pcm_play_dma_status_callback(PCM_DMAST_STARTED);
    }
}

static void sink_init(void)
{
    lark_module_clock(LARK_MODULE_DMA, true);
    dma_stop();
    LARK_DMA_CTL(DMA_CH) = LARK_DMA_CTL_TO_SLOT(LARK_DMA_SLOT_DAC0) |
                           LARK_DMA_CTL_16BIT;
    LARK_DMA_DST(DMA_CH) = 0;   /* the slot selects the FIFO */
    LARK_DMA_IE = (LARK_DMA_IE & ~LARK_DMA_HALF(DMA_CH)) | LARK_DMA_DONE(DMA_CH);
    lark_dac_init();
    nvic_enable_irq(DMA_IRQ);
}

static void sink_postinit(void)
{
    lark_dac_power_up();
    lark_dac_dma_mode();
}

static void sink_set_freq(uint16_t freq)
{
    lark_dac_set_rate(hw_freq_sampr[freq]);
}

static void sink_lock(void)
{
    int old = disable_irq_save();
    if (lock_count++ == 0)
        nvic_disable_irq_sync(DMA_IRQ);
    restore_irq(old);
}

static void sink_unlock(void)
{
    int old = disable_irq_save();
    if (--lock_count == 0)
        nvic_enable_irq(DMA_IRQ);
    restore_irq(old);
}

static void sink_play(const void *addr, size_t size)
{
    playing = true;
    lark_dac_playing(true);
    dma_start(addr, size);
}

static void sink_stop(void)
{
    playing = false;
    dma_stop();
    lark_dac_playing(false);
}

struct pcm_sink builtin_pcm_sink = {
    .caps = {
        .samprs = hw_freq_sampr,
        .num_samprs = HW_NUM_FREQ,
        .default_freq = HW_FREQ_DEFAULT,
        .volume_type = PCM_SINK_HWVOL,  /* the DAC's level (audiohw-lark.c) */
    },
    .ops = {
        .init = sink_init,
        .postinit = sink_postinit,
        .set_freq = sink_set_freq,
        .lock = sink_lock,
        .unlock = sink_unlock,
        .play = sink_play,
        .stop = sink_stop,
    },
};
