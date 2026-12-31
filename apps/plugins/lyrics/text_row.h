/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A row of text at any size and between pixels.
 *
 * The core draws it small and out of sight, with all it knows about
 * right-to-left text, accents and the user's font. That picture is then
 * enlarged. So large text needs no large font, which most cards don't have,
 * and none at all for most scripts. */
#ifndef LYRICS_TEXT_ROW_H
#define LYRICS_TEXT_ROW_H

#include "lib/ui/ui.h"

struct row_look {
    ui_color background, text;
    ui_color filled;                    /* what is sung already */
    int filled_width;                   /* pixels, from where reading
                                         * starts */
    bool from_right;                    /* reading starts at the right */
    int fade_above, fade_below;         /* pixels at the view's edges where
                                         * the text fades out */
};

/* The memory it needs. It keeps nothing there between two rows. */
size_t text_row_memory(void);
void text_row_init(void *memory);

/* Draw with the top left at x (pixels) and y (sixteenths), clipped to
 * `view`. `width` is at full size, `scale` in
 * 1/256 of it. */
void text_row_draw(struct rect view, int x, int y, const char *text,
                   int length, int width, int scale,
                   const struct row_look *look);

#endif
