/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The input side of the SL6806's audio block, for yp3/capture-yp3.c alone:
 * inputs 1 and 2 (the tuner, Y4-F-0231) or input 3 (the microphone,
 * Y4-F-0222), in those facts' order. The block writes memory itself, a period at a
 * time, and ends each with the interrupt it shares with playback. Playback
 * is open, so the audio clock runs (pcm-yp4.c).
 *
 * Not from a datasheet (there is none): the warning in sl6801.h holds here. */
#ifndef CAPTURE_HW_YP4_H
#define CAPTURE_HW_YP4_H

#include "sl6801.h"
#include "pads-sl6806.h"

#define AUD(off)        REG(CODEC_BASE + (off))
#define IN_XFER_START   0x204u  /* the playback side's words + 0x100 */
#define IN_XFER_CTRL    0x208u
#define IN_XFER_ADDR    0x20cu
#define IN_XFER_DONE    (1u << 8)
#define IN_XFER_STOPPED (1u << 11)  /* set by START's bit 2, never seen while
                                     * running (YP4, 2026-12-25) */
#define IN_CTRL         0x200u  /* bits 11:8 the rate code */
#define IN_LEVEL(i)     (0x228u + 0x30u * (i))
#define IN_CHANNEL(i)   (0x220u + 0x30u * (i))
#define IN_SELECT       22u     /* the joined source's field (role inferred) */
#define TUNER_PAD_CFG   0x790u

static inline void aud_field(uint32_t off, unsigned shift, uint32_t mask,
                             uint32_t value)
{
    AUD(off) = (AUD(off) & ~(mask << shift)) | ((value & mask) << shift);
}

static void aux_gain(unsigned left, unsigned right)
{
    aud_field(0x008, 8, 0x1f, left);
    aud_field(0x008, 24, 0x1f, right);
}

static void mic_input_gain(unsigned gain)
{
    aud_field(0x00c, 8, 0x7f, gain);
}

static void inputs_power(void)
{
    AUD(0x000) |= 1u << 24;
    AUD(0x000) |= 1u << 25;
}

static void inputs_open(void)
{
    inputs_power();
    AUD(0x000) |= 0x80000022u;
    AUD(0x000) |= 0x40000000u;
    AUD(0x0fc) &= ~0x1fu;
}

/* The converter, from the levels to its run bits; ROUTE_SET and ROUTE_CLEAR
 * for +0x020, CHANNELS a bit each */
static void stream_open(uint32_t route_set, uint32_t route_clear,
                        unsigned channels)
{
    AUD(IN_CTRL) &= ~2u;
    AUD(IN_CTRL) |= 1;
    for (int twice = 0; twice < 2; twice++)
        for (int i = 0; i < 4; i++)
            aud_field(IN_LEVEL(i), 0, 0x1ff, 0);
    aud_field(IN_CTRL, 8, 0xf, CODEC_RATE_44100);
    AUD(IN_XFER_CTRL) |= 1u << 2;               /* 16-bit */
    AUD(0x020) = (AUD(0x020) | route_set) & ~route_clear;
    for (int i = 0; i < 4; i++) {
        if (channels & (1u << i)) {
            AUD(IN_CHANNEL(i)) &= ~4u;
            AUD(IN_CHANNEL(i)) |= 8;
            AUD(IN_CHANNEL(i)) |= 1;
        } else {
            AUD(IN_CHANNEL(i)) &= ~0xbu;
        }
    }
    AUD(IN_CTRL) |= 2;
    AUD(IN_CTRL) |= 4;
    AUD(IN_XFER_CTRL) |= 0x10;                  /* its interrupt */
}

static void stream_close(void)
{
    for (int i = 0; i < 3; i++) {
        AUD(IN_CHANNEL(i)) &= ~2u;
        AUD(IN_CHANNEL(i)) &= ~1u;
    }
    AUD(0x020) &= ~0xd0d0du;
    AUD(IN_XFER_START) |= 4;
    AUD(IN_XFER_CTRL) &= ~0x10u;
}

static void aux_open(unsigned left, unsigned right)
{
    /* after the tuner's own set-up (Y4-F-0229 step 5) */
    static const uint8_t pads[] = {
        PAD_TUNER_AUDIO_0, PAD_TUNER_AUDIO_1, PAD_TUNER_AUDIO_2,
        PAD_TUNER_AUDIO_3,
    };
    for (unsigned i = 0; i < sizeof pads; i++)
        ((void (*)(uint32_t))ROM_PIN_CONFIG)(PIN_DESC(pads[i], TUNER_PAD_CFG));
    inputs_open();
    for (unsigned half = 0; half < 32; half += 16) {
        aud_field(0x014, half + 5, 0x1f, 0);
        AUD(0x014) = (AUD(0x014) & ~(0x3e3u << half)) |
                     ((IN_SELECT << 5 | 3u) << half);
        AUD(0x008) |= 2u << half;
        sl6801_udelay(2);
        aud_field(0x008, half + 8, 0x1f, half ? right : left);
    }
    stream_open(0xd0d, 0xd0000, 3);
}

static void aux_close(void)
{
    for (unsigned half = 0; half < 32; half += 16) {
        AUD(0x014) &= ~(0x3e3u << half);
        AUD(0x008) &= ~(2u << half);
        aud_field(0x008, half + 8, 0x1f, 0);
    }
}

static void mic_open(unsigned gain)
{
    inputs_open();
    AUD(0x018) |= 3;
    aud_field(0x018, 5, 0x1f, 0);
    aud_field(0x018, 5, 0x1f, IN_SELECT);
    AUD(0x00c) = (AUD(0x00c) & ~(1u << 16)) | 2;
    mic_input_gain(gain);
    inputs_power();
    stream_open(0xd0000, 0xd0d, 4);
}

static void mic_close(void)
{
    AUD(0x00c) &= 0xfffe803cu;
    AUD(0x018) &= ~3u;
    aud_field(0x018, 5, 0x1f, 0);
}

static void arm_period(void)
{
    const uint32_t n = use_mic ? MONO_PERIOD_BYTES : PERIOD_BYTES;
    AUD(IN_XFER_ADDR) = use_mic ? (uint32_t)mono
                                : (uint32_t)ring[produced % PERIODS];
    aud_field(IN_XFER_CTRL, 16, 0xffff, n);
    AUD(IN_XFER_START) = ((3u * n / 4u) << 16) | 1u;
}

/* In the interrupt: whether the input side's transfer ended */
static bool period_done(void)
{
    uint32_t status = AUD(IN_XFER_CTRL);
    AUD(IN_XFER_CTRL) = status;
    return status & IN_XFER_DONE;
}

/* After stream_close(), interrupts off: whether the block has let go of the
 * memory it was writing. In eight stops of the radio it wrote nothing more
 * there, nor at the next start. */
static bool transfer_ended(void)
{
    for (unsigned us = 0; us < 100; us++) {
        uint32_t status = AUD(IN_XFER_CTRL);
        AUD(IN_XFER_CTRL) = status;
        if (status & IN_XFER_STOPPED)
            return true;
        sl6801_udelay(1);
    }
    return false;
}

#endif
