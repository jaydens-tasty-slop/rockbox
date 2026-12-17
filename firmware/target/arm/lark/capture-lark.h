/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef CAPTURE_LARK_H
#define CAPTURE_LARK_H

#include <stdbool.h>
#include <stdint.h>

/* One ADC channel on an analog input (board wiring). LARK_ADC_CTL(adc)
 * takes CTL_SETTLE for 20 ms, then CTL_RUN; then, if PARTNER >= 0, that
 * channel's control word gets PARTNER_BITS. A single-ended input loses
 * 6 dB, which the gain makes up. */
struct lark_adc_input {
    uint8_t adc;
    bool single_ended;
    uint32_t ctl_settle;
    uint32_t ctl_run;
    int8_t partner;
    uint32_t partner_bits;
};

/* A source: one input (mono, played as L = R) or two (left, right) */
struct lark_capture_source {
    const struct lark_adc_input *inputs;
    int count;
    bool mic_bias;
};

/* Capture at 44.1 kHz; MONITOR plays it through the mixer's playback
 * channel. Starting another source stops the current one first. */
void lark_capture_start(const struct lark_capture_source *src, bool monitor);
void lark_capture_stop(void);

/* Per channel (left, right), in 0.1 dB, -12 to +78 dB on top of the
 * single-ended correction; applied now and at the next start */
void lark_capture_set_gain(int left, int right);

#ifdef LARK_DEV
/* The dev shell's `fmmon`, since the capture started: periods captured
 * and taken, those dropped while the monitor played (it fell behind), the
 * times the monitor ran dry */
struct lark_capture_counts {
    unsigned periods, consumed, over, under;
};
void lark_capture_counts(struct lark_capture_counts *c);
#endif

#endif /* CAPTURE_LARK_H */
