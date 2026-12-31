/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Memory for what the app's own thread does between two frames, one thing at a
 * time: nothing is kept there. With few colours (lib/ui/README.md) it is that
 * of the strips, which are only for drawing. */
#ifndef COVERS_BETWEEN_FRAMES_H
#define COVERS_BETWEEN_FRAMES_H

#include "block_picture.h"
#include "db_files.h"

#define GLYPHS_WIDTH  64
#define SONGS_AT_ONCE 4

union between_frames {
    struct {
        rgb565 rows[BLOCK_SIDE * LARGE_SIDE];
        fb_data glyph_rows[2][GLYPHS_WIDTH];
    } cover;                                    /* generated_cover.c */
    struct index_entry songs[SONGS_AT_ONCE];    /* songs.c */
    char text[DB_TEXT_SIZE];
} __attribute__((may_alias));

extern union between_frames *const between_frames;

#endif
