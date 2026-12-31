/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SL6806 PCM sink: the audio block (CODEC_BASE, Y4-F-0028) plays 16-bit
 * stereo at 44.1 kHz from RAM through its own transfer engine, no DMA
 * channel (Y4-F-0131): each buffer Rockbox hands over goes to the block as
 * transfers of up to XFER_MAX bytes, each started from the last one's done
 * interrupt. The block, its PLL and the headphone output open once at init
 * and stay open (Y4-F-0130..0132); the board's speaker amplifier
 * (board-sl6806.h) stays off. The volume is the block's level (audiohw-yp4.c).
 * TODO(yp4): the speaker, from the headphone detect (Y4-F-0135).
 *
 * Not from a datasheet (there is none): the warning in sl6801.h holds here. */
#include <stdbool.h>
#include <stdint.h>

#include "config.h"
#include "system.h"
#include "kernel.h"
#include "audiohw.h"
#include "pcm.h"
#include "pcm-internal.h"
#include "pcm_sampr.h"
#include "pcm_sink.h"
#include "pcm-yp3.h"
#include "sl6801.h"
#include "mmio-sl6801.h"
#include "irq-yp3.h"
#include "dev-yp3.h"
#include "board-sl6806.h"
#include "capture-yp3.h"

#define AUD(off)        REG(CODEC_BASE + (off))

/* The transfer engine (Y4-F-0131; the bits' roles are inferences there) */
#define XFER_START      0x104u  /* ((3n / 4) << 16) | 1 starts; |= 4 stops */
#define XFER_CTRL       0x108u  /* bits 31:16 the byte count n */
#define XFER_DONE       (1u << 8)       /* write 1 to clear */
#define XFER_IRQ_ON     (1u << 4)
#define XFER_16BIT      (1u << 2)
#define XFER_ADDR       0x10cu
#define XFER_MAX        0xfffcu

#define POLLS           1000000u

static bool opened, ready;
static volatile bool playing;
static unsigned locks;
static const uint8_t *next_src;
static size_t next_left;

static void field(uint32_t off, unsigned shift, uint32_t mask, uint32_t value)
{
    AUD(off) = (AUD(off) & ~(mask << shift)) | ((value & mask) << shift);
}

static bool wait_bits(uint32_t addr, uint32_t mask, uint32_t want)
{
    for (uint32_t i = 0; i < POLLS; ++i)
        if ((REG(addr) & mask) == want)
            return true;
    return false;
}

static void pin_config(uint32_t desc)
{
    ((void (*)(uint32_t))ROM_PIN_CONFIG)(desc);
}

/* The levels the volume asks for (audiohw-yp4.c, which sets the floor
 * before the block opens); level 0 is 0 dB, not silent (Y4-F-0205) */
static unsigned level_l, level_r;

static void set_levels_lr(uint32_t left, uint32_t right)
{
    field(0x138, 0, 0x1ff, left);
    field(0x158, 0, 0x1ff, right);
    field(0x178, 0, 0x1ff, left);       /* the third channel, closed */
}

static void set_levels(uint32_t level)
{
    set_levels_lr(level, level);
}

void yp4_audio_levels(unsigned left, unsigned right)
{
    level_l = left;
    level_r = right;
    if (ready)
        set_levels_lr(left, right);
}

/* The block's reset (Y4-F-0130): run once here; nothing here closes */
static void block_reset(void)
{
    AUD(0x100) |= 1;
    sl6801_udelay(20);
    set_levels(0x1ff);
    sl6801_clock_gate_enable(CLK_GATE_ID_CODEC_RAM);
    REG(SYS_REG_20) |= 4;
    for (uint32_t off = 0x400; off < 0x600; off += 4) {
        for (int i = 0; i < 20; ++i) {
            AUD(off) = 0;
            if (!AUD(off))
                break;
        }
    }
    REG(SYS_REG_20) &= ~4u;
    sl6801_clock_gate_disable(CLK_GATE_ID_CODEC_RAM);
}

static void aud_irq(void);

/* Set-up, then the start-up writes (Y4-F-0130) */
static void block_setup(void)
{
    REG(PMU_D8) |= PMU_D8_BIT1;
    sl6801_clock_gate_enable(CLK_GATE_ID_CODEC);
    REG(CLK_SEL_13) |= CLK_SEL_ENABLE;
    block_reset();
    field(0x100, 12, 0xf, 0);
    AUD(0x134) &= ~(1u << 16);
    AUD(0x154) &= ~(1u << 16);
    AUD(0x174) &= ~(1u << 16);
    AUD(0x03c) |= 1u << 10;
    yp3_irq_disable(AUD_IRQ);
    yp3_irq_install(AUD_IRQ, aud_irq);
    yp3_irq_priority(AUD_IRQ, AUD_IRQ_PRIO);
    for (int i = 0; i < 2; ++i) {       /* the input side's */
        AUD(0x008) &= 0xffffc03cu;
        AUD(0x008) &= 0xc03cffffu;
        AUD(0x00c) &= 0xfffe803cu;
        AUD(0x018) &= ~3u;
        field(0x018, 5, 0x1f, 0);
    }
    set_levels(0);
    AUD(0x000) |= 0x20;
    AUD(0x000) |= 1u << 28;
    sl6801_udelay(1000);
    AUD(0x000) &= ~(1u << 28);
    if (sl6806_board.amp_pin) {         /* an output, low: off (Y4-F-0133,
                                         * D30: Y4-F-0216) */
        pin_config(PIN_DESC(sl6806_board.amp_pin, PAD_OUT_LOW));
        pin_config(PIN_DESC(PAD_AUDIO_52, 0x78b));
    }
    /* 0 = a plug (Y4-F-0135) */
    pin_config(PIN_DESC(sl6806_board.hp_detect_pin, PAD_IN_PULLUP));
}

/* The audio PLL at 22.5792 MHz, for 44.1 kHz (Y4-F-0130) */
static bool pll_44k(void)
{
    if (!wait_bits(CLK_AUDIO_PLL1, 1u << 11, 0))
        return false;
    int old = disable_irq_save();
    REG(CLK_AUDIO_PLL0) = (REG(CLK_AUDIO_PLL0) & 0xfc1f0000u) | 0x3040u;
    REG(CLK_AUDIO_PLL1) = (REG(CLK_AUDIO_PLL1) & 0x3800u) | 0xe1b08400u;
    restore_irq(old);
    REG(CLK_AUDIO_PLL0) |= AUDIO_PLL0_ENABLE;
    return wait_bits(CLK_AUDIO_PLL0, 1u << 28, 1u << 28);
}

/* DAC open, left and right, 16-bit samples (Y4-F-0131) */
static void dac_open(void)
{
    AUD(0x000) |= 0x80000022u;
    field(0x110, 0, 0x3ffffff, 0);
    AUD(0x100) = (AUD(0x100) & ~0x00700f00u) | (CODEC_RATE_44100 << 8) |
                 0x00300000u | 2u;
    AUD(XFER_CTRL) |= XFER_16BIT;
    AUD(0x114) |= 2;
    wait_bits(CODEC_BASE + 0x114, 2, 0);  /* no error if it runs out */
    AUD(0x130) |= 3;
    AUD(0x150) |= 3;
    AUD(0x170) &= ~3u;
    set_levels_lr(level_l, level_r);
}

static uint32_t trim_word(void)
{
    sl6801_clock_gate_enable(CLK_GATE_ID_TRIM);
    REG(CLK_SEL_1B) |= CLK_SEL_ENABLE;
    return REG(TRIM_WORD_2C);
}

/* The headphone outputs on, left and right (Y4-F-0132), gains 0 */
static void analog_open(void)
{
    if ((AUD(0x050) & (1u << 29)) && (AUD(0x054) & (1u << 29)) &&
        !(AUD(0x058) & (1u << 29)))
        return;
    AUD(0x030) |= 1;
    AUD(0x030) |= 0x10;
    AUD(0x040) |= 0x200;
    AUD(0x04c) |= 0x20000;
    AUD(0x04c) |= 0x10000;
    AUD(0x040) = (AUD(0x040) & ~0x30u) | 0x20u;
    AUD(0x04c) |= 0x100000;
    AUD(0x040) |= 0x800;
    AUD(0x050) |= 0x8000;
    AUD(0x054) |= 0x8000;
    AUD(0x064) = trim_word() & 0x7f;
    AUD(0x068) = (trim_word() >> 7) & 0x7f;
    sl6801_udelay(10000);
    AUD(0x050) |= 0x10000000;
    AUD(0x054) |= 0x10000000;
    AUD(0x050) |= 0x20000000;
    AUD(0x054) |= 0x20000000;
    AUD(0x04c) |= 0x30;
    AUD(0x04c) |= 3;
    sl6801_udelay(10000);
    field(0x050, 0, 0xfff, 0xfff);
    field(0x054, 0, 0xfff, 0xfff);
    sl6801_udelay(10000);
    AUD(0x04c) &= ~3u;
    field(0x030, 16, 0x1f, 0);
    field(0x030, 24, 0x1f, 0);
}

static void xfer_start(const void *addr, size_t n)
{
    AUD(XFER_ADDR) = (uint32_t)(uintptr_t)addr;
    field(XFER_CTRL, 16, 0xffff, n);
    AUD(XFER_START) = ((3u * n / 4u) << 16) | 1u;
}

static bool xfer_wait_done(void)
{
    bool done = wait_bits(CODEC_BASE + XFER_CTRL, XFER_DONE, XFER_DONE);
    AUD(XFER_CTRL) = AUD(XFER_CTRL);
    return done;
}

static void xfer_stop(void)
{
    AUD(XFER_START) |= 4;
    AUD(XFER_CTRL) &= ~XFER_IRQ_ON;
}

/* The stream open, at 44.1 kHz (Y4-F-0131): PLL, DAC, one 16-byte
 * transfer of zeros, then the analog open */
static bool stream_open(void)
{
    static uint32_t zeros[4];           /* in RAM: the block reads it */
    if (!pll_44k())
        return false;
    dac_open();
    AUD(XFER_CTRL) |= XFER_IRQ_ON;
    xfer_start(zeros, sizeof zeros);
    bool done = xfer_wait_done();
    analog_open();
    AUD(XFER_CTRL) |= XFER_IRQ_ON;
    yp3_irq_clear(AUD_IRQ);
    yp3_irq_enable(AUD_IRQ);
    return done;
}

/* The block reads SRAM only, by words */
static bool valid_buffer(const void *addr, size_t size)
{
    uintptr_t a = (uintptr_t)addr;
    return size && !(a & 3) && !(size & 3) && a >= SL6801_RAM_BASE &&
           a + size <= SL6801_HIGH_RAM_BASE + SL6801_HIGH_RAM_SIZE;
}

static void next_xfer(void)
{
    size_t n = next_left > XFER_MAX ? XFER_MAX : next_left;
    const uint8_t *p = next_src;
    next_src += n;
    next_left -= n;
    xfer_start(p, n);
}

#ifdef YP3_DEV
static unsigned long tone_irqs;
#endif

static void output_irq(void)
{
    uint32_t status = AUD(XFER_CTRL);
    AUD(XFER_CTRL) = status;
#ifdef YP3_DEV
    tone_irqs++;
#endif
    if (!(status & XFER_DONE) || !playing)
        return;
    if (!next_left) {
        const void *addr = NULL;
        size_t size = 0;
        if (!pcm_play_dma_complete_callback(PCM_DMAST_OK, &addr, &size) ||
            !valid_buffer(addr, size)) {
            playing = false;
            xfer_stop();
            return;
        }
        next_src = addr;
        next_left = size;
        pcm_play_dma_status_callback(PCM_DMAST_STARTED);
        if (!playing)
            return;
    }
    next_xfer();
}

static void aud_irq(void)
{
#if INPUT_SRC_CAPS != 0
    yp3_capture_irq();
#endif
    output_irq();
}

#ifdef YP3_DEV
#include <stdlib.h>
#include "fixedpoint.h"

/* TODO(cleanup): "tone=SECONDS": 1 kHz left, 1.5 kHz right at -12 dBFS,
 * first straight to the block from the early dev checks, timing its
 * transfers (the PLL and rate code), then at the sink's init (after the
 * card) through pcm_play_data (the done interrupt and the core's
 * callbacks). The speaker amplifier stays off. */
#define TONE_FRAMES 441             /* 10 ms: 10 and 15 whole periods */
#define TONE_LEVEL  YP4_LEVEL_0DB
#define TONE_AMP    8231            /* -12 dBFS, Q15 */
static int16_t tone[TONE_FRAMES * 2] __attribute__((aligned(4)));
static long tone_until;
static int tone_seconds;
static long tone_stack[256];

static int16_t tone_sample(unsigned periods, unsigned i)
{
    long c;
    uint32_t phase = (uint32_t)(((uint64_t)periods * i << 32) / TONE_FRAMES);
    return (int16_t)(((int64_t)fp_sincos(phase, &c) * TONE_AMP) >> 31);
}

static void tone_fill(void)
{
    for (unsigned i = 0; i < TONE_FRAMES; ++i) {
        tone[2 * i] = tone_sample(10, i);
        tone[2 * i + 1] = tone_sample(15, i);
    }
}

static void tone_more(const void **start, size_t *size)
{
    if (TIME_BEFORE(current_tick, tone_until)) {
        *start = tone;
        *size = sizeof tone;
    } else {
        *size = 0;
    }
}

static void tone_direct(void)
{
    unsigned n = 0;
    uint32_t busy = 0, t_start = sl6801_us();
    set_levels(TONE_LEVEL);
    yp3_irq_disable(AUD_IRQ);
    while (sl6801_us() - t_start < tone_seconds * 1000000u) {
        uint32_t t0 = sl6801_us();
        xfer_start(tone, sizeof tone);
        bool done = false;
        while (!done && sl6801_us() - t0 < 100000u)
            done = AUD(XFER_CTRL) & XFER_DONE;
        busy += sl6801_us() - t0;
        AUD(XFER_CTRL) = AUD(XFER_CTRL);
        if (!done) {
            dev_log("tone: transfer %u never done (ctrl %08lx)", n,
                    (unsigned long)AUD(XFER_CTRL));
            break;
        }
        /* twice a second: the heartbeat thread runs, so the recovery
         * watchdog keeps being fed */
        if (++n % 50 == 0)
            yield();
    }
    yp3_irq_clear(AUD_IRQ);
    yp3_irq_enable(AUD_IRQ);
    dev_log("tone direct: %u x %u frames in %lu us busy: %lu frames/s", n,
            TONE_FRAMES, (unsigned long)busy, busy ?
            (unsigned long)((uint64_t)n * TONE_FRAMES * 1000000u / busy) : 0);
    set_levels_lr(level_l, level_r);
}

static void tone_thread(void)
{
    sleep(2 * HZ);
    unsigned long irqs0 = tone_irqs;
    long t0 = current_tick;
    tone_until = t0 + tone_seconds * HZ;
    pcm_play_data(tone_more, NULL, tone, sizeof tone);
    while (pcm_is_playing() && TIME_BEFORE(current_tick, tone_until + HZ))
        sleep(HZ / 10);
    long t1 = current_tick;
    pcm_play_stop();
    dev_log("tone via pcm: %lu interrupts in %ld ticks (%lu frames/s)",
            tone_irqs - irqs0, t1 - t0, t1 > t0 ?
            (unsigned long)((tone_irqs - irqs0) * TONE_FRAMES * HZ /
                            (unsigned long)(t1 - t0)) : 0);
    while (1)
        sleep(HZ * 3600);
}

static bool tone_config(void)
{
    char v[8];
    if (!dev_config("tone", v, sizeof v) || atoi(v) <= 0)
        return false;
    tone_seconds = atoi(v) > 30 ? 30 : atoi(v);
    tone_fill();
    return true;
}
#endif

static bool block_open(void)
{
    if (!opened) {
        opened = true;
        block_setup();
        ready = stream_open();
        dev_log("pcm: %s; trim word %08lx", ready ? "open" : "open failed",
                (unsigned long)REG(TRIM_WORD_2C));
    }
    return ready;
}

#ifdef YP3_DEV
void yp4_pcm_dev_tone(void)
{
    if (tone_config() && block_open())
        tone_direct();
}
#endif

static void sink_init(void)
{
    audiohw_preinit();
    block_open();
#ifdef YP3_DEV
    if (ready && tone_config())
        create_thread(tone_thread, tone_stack, sizeof tone_stack, 0,
                      "dev tone" IF_PRIO(, PRIORITY_PLAYBACK) IF_COP(, CPU));
#endif
}

static void sink_set_freq(uint16_t freq)
{
    (void)freq;                 /* 44.1 kHz only (HW_SAMPR_CAPS) */
}

static void sink_lock(void)
{
    int old = disable_irq_save();
    if (locks++ == 0)
        yp3_irq_disable(AUD_IRQ);
    restore_irq(old);
}

static void sink_unlock(void)
{
    int old = disable_irq_save();
    if (--locks == 0)
        yp3_irq_enable(AUD_IRQ);
    restore_irq(old);
}

static void sink_play(const void *addr, size_t size)
{
    if (!ready || !valid_buffer(addr, size)) {
        dev_log("pcm: play refused (%p, %u)", addr, (unsigned)size);
        return;
    }
    int old = disable_irq_save();
    next_src = addr;
    next_left = size;
    playing = true;
    AUD(XFER_CTRL) |= XFER_IRQ_ON;
    next_xfer();
    restore_irq(old);
}

static void sink_stop(void)
{
    int old = disable_irq_save();
    playing = false;
    next_left = 0;
    xfer_stop();
    restore_irq(old);
}

struct pcm_sink builtin_pcm_sink = {
    .caps = {
        .samprs       = hw_freq_sampr,
        .num_samprs   = HW_NUM_FREQ,
        .default_freq = HW_FREQ_DEFAULT,
        .volume_type  = PCM_NATIVE_VOLUME_TYPE,
    },
    .ops = {
        .init     = sink_init,
        .postinit = audiohw_postinit,
        .set_freq = sink_set_freq,
        .lock     = sink_lock,
        .unlock   = sink_unlock,
        .play     = sink_play,
        .stop     = sink_stop,
    },
};

#ifdef YP3_DEV
/* The dev profiler's filter on late audio periods (kernel-sl6801.c):
 * not measured here. */
struct yp3_pcm_late yp3_pcm_late;

long yp3_pcm_late_now(void)
{
    return 0;
}
#endif
