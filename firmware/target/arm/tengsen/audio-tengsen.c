/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * The Tengsen players' audio inputs (capture-lark.c): the FM tuner's left
 * and right on INPUT1P and INPUT1N, single-ended, into ADC1 and ADC3 (both
 * players, L-F-0043); each player's microphone on the INPUT0 pair,
 * differential, into ADC0 (L-F-0050 on the TS28; a player with
 * SRC_CAP_MIC).
 */
#include "config.h"
#include "system.h"
#include "audio.h"
#include "audiohw.h"
#include "capture-lark.h"

/* Control words while each input settles and then (stock's values) */
#if INPUT_SRC_CAPS & SRC_CAP_MIC
static const struct lark_adc_input mic_inputs[] = {
    { .adc = 0, .ctl_settle = 0x170bf3, .ctl_run = 0x1003f0, .partner = -1 },
};
#endif

static const struct lark_adc_input fm_inputs[] = {
    { .adc = 1, .single_ended = true, .ctl_settle = 0x170f37,
      .ctl_run = 0x100734, .partner = -1 },
    { .adc = 3, .single_ended = true, .ctl_settle = 0x170f07,
      .ctl_run = 0x100704, .partner = 1, .partner_bits = 0xc4 },
};

#if INPUT_SRC_CAPS & SRC_CAP_MIC
static const struct lark_capture_source mic_source = {
    .inputs = mic_inputs, .count = ARRAYLEN(mic_inputs), .mic_bias = true,
};
#endif

static const struct lark_capture_source fm_source = {
    .inputs = fm_inputs, .count = ARRAYLEN(fm_inputs),
};

/* 0.1 dB: the settings' defaults (lark_codec.h) until recording or the
 * recording screen applies the settings */
static int line_l = LARK_LINE_GAIN_DEFAULT, line_r = LARK_LINE_GAIN_DEFAULT;
static int mic = LARK_MIC_GAIN_DEFAULT;
static int gain_type = -1;      /* the source capturing now */

static void apply_gain(void)
{
    if (gain_type == AUDIO_GAIN_MIC)
        lark_capture_set_gain(mic, mic);
    else if (gain_type == AUDIO_GAIN_LINEIN)
        lark_capture_set_gain(line_l, line_r);
}

void audiohw_set_recvol(int left, int right, int type)
{
    if (type == AUDIO_GAIN_MIC) {
        mic = left;
    } else {
        line_l = left;
        line_r = right;
    }
    if (type == gain_type)
        apply_gain();
}

/* The radio selects the FM input while it plays and deselects it on pause
 * or exit (apps/radio/radio.c); recording selects the mic. The tuner plays
 * through the DAC; the mic does not. */
void audio_input_mux(int source, unsigned flags)
{
    if (source == AUDIO_SRC_FMRADIO && !(flags & SRCF_FMRADIO_PAUSED)) {
        gain_type = AUDIO_GAIN_LINEIN;
        apply_gain();
        lark_capture_start(&fm_source, true);
#if INPUT_SRC_CAPS & SRC_CAP_MIC
    } else if (source == AUDIO_SRC_MIC) {
        gain_type = AUDIO_GAIN_MIC;
        apply_gain();
        lark_capture_start(&mic_source, false);
#endif
    } else {
        gain_type = -1;
        lark_capture_stop();
    }
}

void audio_set_output_source(int source)
{
    (void)source;
}
