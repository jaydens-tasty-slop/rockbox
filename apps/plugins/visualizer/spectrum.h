/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The frequencies in the sound of this moment. */
#ifndef VISUALIZER_SPECTRUM_H
#define VISUALIZER_SPECTRUM_H

#include "plugin.h"

/* The part of the spectrum that is shown */
#define LOWEST_HERTZ    40
#define HIGHEST_HERTZ   20000

/* Analyse the newest samples, with the user's window function. The results
 * stay in the workspace until something else uses it. */
void spectrum_update(void);

/* Share the shown frequencies out over `count` bands, evenly or by octaves
 * as the user chose, and give each band's level */
void spectrum_bands(int16_t *levels, int count);
/* The same, always by octaves */
void spectrum_octave_bands(int16_t *levels, int count);
/* Where a frequency is shown, 0..FULL_POSITION */
int spectrum_position(int hertz);

/* The strongest frequency, and its level */
struct tone { int hertz; int level; };
struct tone spectrum_strongest(void);

/* The level of each of the twelve notes, whatever its octave; 0 is C */
#define NOTES 12
void spectrum_notes(int16_t levels[NOTES]);

#endif
