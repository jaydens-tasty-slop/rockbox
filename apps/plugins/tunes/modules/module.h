/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The parts of the module player; libmikmod is in apps/plugins/mikmod. */
#ifndef TUNES_MODULE_H
#define TUNES_MODULE_H

#define NO_MMSUPP_DEFINES       /* they would rename what is in rb-> */
#include "../common/format.h"
#include "../common/words.h"
#include "../../mikmod/mikmod_internals.h"

extern MODULE *module;          /* NULL: none is open */

/* The track of a channel in the pattern at a position of the song, or
 * NULL */
UBYTE *module_track(int position, int channel);
/* Rows in it; 0 if there is no pattern */
int module_rows(int position);

/* timing.c: when each position starts */
void timing_measure(void);
long timing_length(void);               /* ms */
long timing_start(int position);        /* ms; -1: it is never played */
int timing_position_at(long time);

/* pattern.c: the picture */
void pattern_draw(struct rect area, const struct channel_strip *strip,
                  const struct moment *moment);

/* names.c: pages of text */
extern const struct text_page module_pages[];
extern const int module_page_count;

#endif
