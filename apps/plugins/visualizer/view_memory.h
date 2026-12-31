/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The views' larger arrays. One view shows at a time, so they share their
 * memory: a view fills its part anew in its enter(). */
#ifndef VISUALIZER_VIEW_MEMORY_H
#define VISUALIZER_VIEW_MEMORY_H

#include "level.h"
#include "samples.h"

/* ---- the scope ---- */

/* How far a column of the drawing reaches, in samples */
struct reach { int16_t low, high; };

/* ---- the spectrogram ---- */

/* An even number; fewer where the spectrum is coarser too (SAMPLE_BITS) */
#define HISTORY_BANDS   (PLUGIN_BUFFER_SIZE > 0x10000 ? 96 : 72)
#define HISTORY_COLUMNS 120

/* ---- the tide ---- */

#define HILLS           5
#define HALF_WIDTH      (LCD_WIDTH / 2)

union view_memory {
    /* The wave as it is shown, or the history as a ring */
    struct reach scope[CHANNELS][LCD_WIDTH];
    /* Two bands' shades to a byte, the lower one in the low half */
    uint8_t spectrogram[HISTORY_COLUMNS][HISTORY_BANDS / 2];
    struct falling_level spectrum[LCD_WIDTH / 2];
    /* From the middle outwards, 1/16 px: the hills' heights now, and with no
     * sound */
    struct { int16_t outline[HILLS][HALF_WIDTH + 1],
                     rest[HILLS][HALF_WIDTH + 1]; } tide;
};
extern union view_memory view_memory;

#endif
