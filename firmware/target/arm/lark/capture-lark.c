/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Lark audio capture: ADC channels into a ring of periods by DMA. The ring
 * feeds pcm_record and, for the radio, the mixer's playback channel: there
 * is no analog path from the inputs to the headphones, so the DAC plays
 * what the ADC takes in. Both run from audio PLL 0, so the ring never
 * drifts. Registers in lark.h; the analog set-up values are the hardware's
 * power-up configuration, bits not decoded beyond the names below.
 *
 * NOT FROM A DATASHEET: the ADC's fields and values come from the Lark
 * clean room's facts (L-F-0043, L-F-0050, L-F-0051) and from the TS17's
 * bring-up and measurement, as lark.h's do.
 */
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "audio.h"
#include "pcm.h"
#include "pcm_sampr.h"
#include "pcm_mixer.h"
#include "pcm-internal.h"
#include "nvic-arm.h"
#include "gpio-lark.h"
#include "capture-lark.h"
#include "dac-lark.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#define DMA_CH          LARK_DMA_CH_CAPTURE
#define DMA_IRQ         LARK_IRQ_DMA(DMA_CH)
#define PERIOD_FRAMES   256             /* 5.8 ms */
#define PERIODS         5               /* see dma4_irq_handler() */
#define FRAME_BYTES     4               /* 16-bit stereo */
#define PERIOD_BYTES    (PERIOD_FRAMES * FRAME_BYTES)
#define MONO_BYTES      (PERIOD_FRAMES * 2)
#define REFILL          2               /* periods queued before the monitor plays */
#if REFILL > PERIODS - 2
#error "the ring never holds REFILL periods (dma4_irq_handler)"
#endif

#define VMIC_ON         0x00c00000u
#define VMIC_LEVEL_MASK 0x00000cccu
#define VMIC_LEVEL      0x00000888u
#define VMIC_MIC_BIAS   0x00000333u
#define CLK_ADC_MASK    0x0000b1ffu
#define CLK_ADC_44K     0x00001003u     /* audio PLL 0 / 4 */
#define CLK_ADC_FIFO    (1u << 24)
#define CLK_ADC_CHANNELS 0x00e00000u
#define CLK_ADC_CH_MASK 0x00f00000u
#define FIFOCTL_MASK    0x3fffu
#define FIFOCTL_ON      (1u << 0)
#define FIFOCTL_DMA16   0x0893u         /* on, DMA requests at 8 samples, 16-bit */
#define DIGCTL_RATE_MASK 0x00030030u    /* 0: above 16 kHz */
#define DIGCTL_RUN(n)   (0x1000u << (n))
#define DIGCTL_RUN_MASK 0xf000u
#define CH_FILTER_MASK  0x7f0u
#define CH_FILTER_START 0x110u          /* for the first 30 ms */
#define CH_ON           0xc00u
#define CH_ON_BIT       0x800u
#define CH_ENABLE       0x8000u
#define CH_DMIC         0x20000u
#define CH_DIGITAL_MASK 0xfu
#define ADC_BIAS_ON     0x10000000u
#define CTL_COARSE_MASK 0x3u
#define CTL_ANALOG_SHIFT 12
#define CTL_ANALOG_MASK (0xfu << CTL_ANALOG_SHIFT)
#define CTL_SE_SHIFT    16              /* single-ended: coarse | 4 */
#define CTL_SE_MASK     (0x7u << CTL_SE_SHIFT)
#define CTL_SE_FLAG     4u

#define FILTER_SETTLE   (HZ * 30 / 1000 + 1)
#define INPUT_SETTLE    (HZ * 20 / 1000 + 1)

/* Gain = analog[a] + 6 dB coarse + 3.5 dB digital, in 0.5 dB units here;
 * coarse steps go with analog 12..15 only. -12 to +84 dB. */
static const int8_t analog_gain[16] = {
    -24, -18, -12, -6, 0, 6, 12, 15, 18, 21, 24, 27, 30, 33, 36, 39,
};
#define COARSE_STEP     12
#define DIGITAL_STEP    7
#define COARSE_ANALOG_MIN 12
#define SINGLE_ENDED_LOSS 60            /* 0.1 dB */

static uint32_t dma_buf[2][PERIOD_FRAMES] CACHEALIGN_ATTR;
static uint32_t ring[PERIODS][PERIOD_FRAMES];
static uint32_t silence[64];
static const struct lark_capture_source *cur;
static volatile unsigned produced, consumed;
static unsigned over, under;            /* periods the monitor fell behind by
                                         * and its dry spells (lark_capture_counts) */
static int dma_next;
static bool running, monitoring, refilling;
static int gain_tenths[2];

static void apply_gain(const struct lark_adc_input *in, int tenths)
{
    int want = tenths + (in->single_ended ? SINGLE_ENDED_LOSS : 0);
    want = (want + (want >= 0 ? 2 : -2)) / 5;
    /* Nearest; of equals, the one with the least digital gain (noise) */
    int best_err = INT_MAX, bc = 0, ba = 0, bd = 0;
    for (int d = 0; d < 16; d++)
        for (int c = 0; c <= 2; c++)
            for (int a = c ? COARSE_ANALOG_MIN : 0; a < 16; a++) {
                int err = abs(analog_gain[a] + COARSE_STEP * c +
                              DIGITAL_STEP * d - want);
                if (err < best_err)
                    best_err = err, bc = c, ba = a, bd = d;
            }

    uint32_t ctl = LARK_ADC_CTL(in->adc) & ~(CTL_COARSE_MASK | CTL_ANALOG_MASK);
    ctl |= bc | (uint32_t)ba << CTL_ANALOG_SHIFT;
    if (in->single_ended)
        ctl = (ctl & ~CTL_SE_MASK) | (uint32_t)(bc | CTL_SE_FLAG) << CTL_SE_SHIFT;
    LARK_ADC_CTL(in->adc) = ctl;
    LARK_ADC_CH_DIGCTL(in->adc) =
        (LARK_ADC_CH_DIGCTL(in->adc) & ~CH_DIGITAL_MASK) | bd;
}

static void apply_gains(void)
{
    for (int i = 0; i < cur->count; i++)
        apply_gain(&cur->inputs[i], gain_tenths[i]);
}

static void adc_on(const struct lark_capture_source *src)
{
    const struct lark_adc_input *in = src->inputs;
    lark_module_clock(LARK_MODULE_ADC, true);
    LARK_ADC_VMIC = (LARK_ADC_VMIC & ~VMIC_LEVEL_MASK) | VMIC_ON | VMIC_LEVEL;
    if (src->mic_bias)
        LARK_ADC_VMIC |= VMIC_MIC_BIAS;

    lark_audio_pll_capture(true);
    LARK_CLK_ADC = (LARK_CLK_ADC & ~CLK_ADC_MASK) | CLK_ADC_44K;
    LARK_ADC_FIFOCTL &= ~FIFOCTL_ON;
    LARK_CLK_ADC &= ~CLK_ADC_FIFO;
    LARK_ADC_FIFOCTL = (LARK_ADC_FIFOCTL & ~FIFOCTL_MASK) | FIFOCTL_DMA16;
    LARK_CLK_ADC |= CLK_ADC_FIFO;
    LARK_ADC_DIGCTL &= ~DIGCTL_RATE_MASK;

    for (int i = 0; i < src->count; i++)
        LARK_ADC_CH_DIGCTL(in[i].adc) = (LARK_ADC_CH_DIGCTL(in[i].adc) &
                                         ~CH_FILTER_MASK) | CH_FILTER_START | CH_ON;
    sleep(FILTER_SETTLE);
    for (int i = 0; i < src->count; i++) {
        volatile unsigned long *ch = &LARK_ADC_CH_DIGCTL(in[i].adc);
        *ch = (*ch & ~CH_FILTER_MASK) | CH_ON;
        LARK_CLK_ADC |= CLK_ADC_CHANNELS;
        *ch = (*ch & ~CH_DMIC) | CH_ENABLE;
    }
    LARK_ADC_BIAS |= ADC_BIAS_ON;

    for (int i = 0; i < src->count; i++) {
        LARK_ADC_CTL(in[i].adc) = in[i].ctl_settle;
        sleep(INPUT_SETTLE);
        LARK_ADC_CTL(in[i].adc) = in[i].ctl_run;
        if (in[i].partner >= 0)
            LARK_ADC_CTL(in[i].partner) |= in[i].partner_bits;
    }
}

static void adc_off(const struct lark_capture_source *src)
{
    LARK_ADC_FIFOCTL &= ~FIFOCTL_ON;
    LARK_CLK_ADC &= ~CLK_ADC_FIFO;
    for (int i = 0; i < src->count; i++) {
        int n = src->inputs[i].adc;
        LARK_ADC_CH_DIGCTL(n) &= ~CH_ON_BIT;
        LARK_ADC_DIGCTL &= ~DIGCTL_RUN(n);
        LARK_ADC_CH_DIGCTL(n) &= ~CH_ENABLE;
    }
    LARK_CLK_ADC &= ~CLK_ADC_CH_MASK;
    for (int n = 0; n < LARK_ADC_CHANNELS; n++)
        LARK_ADC_CTL(n) = 0;
    if (src->mic_bias)
        LARK_ADC_VMIC &= ~VMIC_MIC_BIAS;
    lark_audio_pll_capture(false);
}

static void dma_arm(int which)
{
    LARK_DMA_DST(DMA_CH) = lark_dma_address(dma_buf[which]);
    LARK_DMA_LEN(DMA_CH) = cur->count == 1 ? MONO_BYTES : PERIOD_BYTES;
    LARK_DMA_START(DMA_CH) = LARK_DMA_GO;
}

#ifdef HAVE_RECORDING
static uint8_t * volatile rec_ptr;
static size_t rec_left;
static bool recording;
static int rec_locks;

static void record_period(const uint8_t *src)
{
    size_t size = PERIOD_BYTES;
    while (recording && size) {
        size_t n = MIN(size, rec_left);
        memcpy(rec_ptr, src, n);
        rec_ptr += n;
        rec_left -= n;
        src += n;
        size -= n;
        if (!rec_left) {
            void *addr = NULL;
            size_t next = 0;
            if (pcm_rec_dma_complete_callback(PCM_DMAST_OK, &addr, &next) &&
                addr && next) {
                rec_ptr = addr;
                rec_left = next;
            } else {
                recording = false;
            }
        }
    }
}
#endif

void dma4_irq_handler(void)
{
    LARK_DMA_PEND = LARK_DMA_DONE(DMA_CH) | LARK_DMA_HALF(DMA_CH);
    if (!running)
        return;
    int done = dma_next;
    dma_next ^= 1;
    dma_arm(dma_next);

    /* The DMA wrote around the cache: read the uncached view */
    const void *src = (const void *)lark_dma_address(dma_buf[done]);
    /* The period get_more() handed out last is still the mixer's, and the
     * new one goes in the slot after the waiting ones: past PERIODS - 2
     * waiting it would land on the mixer's. With five, up to three wait:
     * the capture and the mixer share a clock, but their turns can swap, and
     * a swap takes a period ahead without a drop. */
    if (produced - consumed >= PERIODS - 2) {
        consumed++;                     /* the oldest goes */
        over += monitoring;             /* without a monitor nothing takes them */
    }
    uint32_t *dst = ring[produced % PERIODS];
    if (cur->count == 1) {
        const uint16_t *s = src;
        for (int i = 0; i < PERIOD_FRAMES; i++)
            dst[i] = s[i] | (uint32_t)s[i] << 16;
    } else {
        memcpy(dst, src, PERIOD_BYTES);
    }
#ifdef HAVE_RECORDING
    record_period((const uint8_t *)dst);
#endif
    produced++;
}

/* The mixer's playback channel: the newest captured periods */
static void get_more(const void **start, size_t *size)
{
    if (produced - consumed >= (refilling ? REFILL : 1u)) {
        refilling = false;
        *start = ring[consumed++ % PERIODS];
        *size = PERIOD_BYTES;
    } else {
        if (!refilling)
            under++;
        refilling = true;
        *start = silence;
        *size = sizeof(silence);
    }
}

static const struct mixer_play_cbs monitor_cbs = { .get_more = get_more };

static void monitor_start(void)
{
    mixer_set_frequency(SAMPR_44);
    monitoring = true;
    refilling = true;
    mixer_channel_set_amplitude(PCM_MIXER_CHAN_PLAYBACK, MIX_AMP_UNITY);
    mixer_channel_play_data(PCM_MIXER_CHAN_PLAYBACK, &monitor_cbs,
                            silence, sizeof(silence));
}

#ifdef LARK_DEV
void lark_capture_counts(struct lark_capture_counts *c)
{
    int old = disable_irq_save();
    c->periods = produced;
    c->consumed = consumed;
    c->over = over;
    c->under = under;
    restore_irq(old);
}
#endif

void lark_capture_set_gain(int left, int right)
{
    gain_tenths[0] = left;
    gain_tenths[1] = right;
    if (running)
        apply_gains();
}

void lark_capture_start(const struct lark_capture_source *src, bool monitor)
{
    if (running && src == cur) {
        if (monitor && !monitoring)
            monitor_start();
        return;
    }
    lark_capture_stop();
    cur = src;
    adc_on(src);
    apply_gains();

    produced = consumed = over = under = 0;
    dma_next = 0;
    discard_dcache_range(dma_buf, sizeof(dma_buf));
    lark_module_clock(LARK_MODULE_DMA, true);
    lark_audio_dma_stop(DMA_CH);
    int old = disable_irq_save();
    LARK_DMA_CTL(DMA_CH) = LARK_DMA_CTL_FROM_SLOT(LARK_DMA_SLOT_ADC0) |
                           LARK_DMA_CTL_16BIT;
    LARK_DMA_SRC(DMA_CH) = LARK_ADC_FIFO0;
    LARK_DMA_IE = (LARK_DMA_IE & ~LARK_DMA_HALF(DMA_CH)) | LARK_DMA_DONE(DMA_CH);
    running = true;
    uint32_t run = 0;
    for (int i = 0; i < src->count; i++)
        run |= DIGCTL_RUN(src->inputs[i].adc);
    LARK_ADC_DIGCTL = (LARK_ADC_DIGCTL & ~DIGCTL_RUN_MASK) | run;
    dma_arm(0);
#ifdef HAVE_RECORDING
    if (!rec_locks)
#endif
        nvic_enable_irq(DMA_IRQ);
    restore_irq(old);

    if (monitor)
        monitor_start();
}

void lark_capture_stop(void)
{
    if (!running)
        return;
    if (monitoring)
        mixer_channel_stop(PCM_MIXER_CHAN_PLAYBACK);
    monitoring = false;
    int old = disable_irq_save();
    running = false;
    nvic_disable_irq(DMA_IRQ);
    restore_irq(old);
    lark_audio_dma_stop(DMA_CH);    /* the ADC still feeds the last period */
    adc_off(cur);
}

#ifdef HAVE_RECORDING
/* pcm_record only taps the stream that audio_input_mux() started */
void pcm_rec_lock(void)
{
    int old = disable_irq_save();
    if (rec_locks++ == 0)
        nvic_disable_irq_sync(DMA_IRQ);
    restore_irq(old);
}

void pcm_rec_unlock(void)
{
    int old = disable_irq_save();
    if (rec_locks > 0 && --rec_locks == 0 && running)
        nvic_enable_irq(DMA_IRQ);
    restore_irq(old);
}

/* pcm_init_recording() stops the mixer, which had the monitor */
void pcm_rec_dma_init(void)
{
    if (running && monitoring)
        monitor_start();
}

void pcm_rec_dma_close(void)
{
    pcm_rec_dma_stop();
    if (running && monitoring &&
        mixer_channel_status(PCM_MIXER_CHAN_PLAYBACK) != CHANNEL_PLAYING)
        monitor_start();
}

void pcm_rec_dma_start(void *addr, size_t size)
{
    int old = disable_irq_save();
    rec_ptr = addr;
    rec_left = size;
    recording = true;
    restore_irq(old);
}

void pcm_rec_dma_stop(void)
{
    int old = disable_irq_save();
    recording = false;
    restore_irq(old);
}

/* How far the buffer pcm_rec_dma_start() got is filled: pcm.c takes the peaks
 * from where it last looked up to there. */
const void *pcm_rec_dma_get_peak_buffer(void)
{
    return rec_ptr;
}
#endif /* HAVE_RECORDING */
