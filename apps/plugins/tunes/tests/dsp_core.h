/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the MIDI player uses of the sound effects, which app.c only passes the
 * sound through */
#include <stdint.h>

enum { CODEC_IDX_AUDIO };
enum {
    DSP_RESET, DSP_FLUSH, DSP_SET_OUT_FREQUENCY, DSP_SET_SAMPLE_DEPTH,
    DSP_SET_FREQUENCY, DSP_SET_STEREO_MODE,
};
enum { STEREO_INTERLEAVED };

struct dsp_config;
struct dsp_buffer {
    int remcount;
    const void *pin[2];
    int16_t *p16out;
    int bufcount;
    unsigned proc_mask;
};
