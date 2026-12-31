/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Lyrics broken into rows, and how high each line is.
 *
 * A line is drawn in two sizes: small among the others and large while it is
 * sung. It is broken into rows once, for the large size, so that it can grow
 * from one to the other. Sizes are in 1/256 of the UI font's, heights in
 * sixteenths of a pixel. */
#ifndef LYRICS_LAYOUT_H
#define LYRICS_LAYOUT_H

#include "lyrics.h"
#include "lib/ui/ui.h"

#define FULL_SIZE       256
#define EMPHASIS_FULL   256             /* the line is at its large size */

struct row {
    int start, length;                  /* bytes in the line's text */
    int width;                          /* pixels at FULL_SIZE */
};

/* Break all the lines for a view of this size; again when the size or the
 * settings change. `has_sizes`: a line is large while it is sung. */
void layout_prepare(struct lyrics *lyrics, int width, int height,
                    bool has_sizes);

/* The size of a line's text, `emphasis` of the way from small to large */
int layout_scale(const struct lyrics *lyrics, int line, int emphasis);
int layout_row_height(int scale);
int layout_line_height(const struct lyrics *lyrics, int line, int emphasis);

/* The row after `row`; start with one of length 0 at 0. false: that was the
 * last. */
bool layout_next_row(const struct lyrics *lyrics, int line, struct row *row);
/* The width of a part of a text at FULL_SIZE */
int layout_text_width(const char *text, int length);

#endif
