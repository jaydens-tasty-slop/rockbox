/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The pictures in memory: those the screen shows. A screen says what it wants
 * and draws what is there; pictures_load() gets one more at a time. */
#ifndef COVERS_PICTURES_H
#define COVERS_PICTURES_H

#include "album_list.h"
#include "block_picture.h"

/* Memory for so many small pictures; a large one takes the place of four */
#define PICTURE_UNITS 12
#define PICTURES_BYTES (PICTURE_UNITS * SMALL_BYTES)

void pictures_init(void *memory);
/* How the memory is used: so many large pictures, the rest small ones */
void pictures_arrange(int large_count);
/* Lend the memory after the first large picture to something else; the next
 * pictures_arrange() takes it back */
void *pictures_lend(size_t *size);

struct picture_wish { int number, side; };
/* The most important first; no more than there is room for */
void pictures_want(const struct picture_wish *wishes, int count);
/* Get one of those not there yet. true: there is something new to draw. */
bool pictures_load(void);

/* A picture in memory. `blocks` NULL: not loaded yet. */
struct picture_view {
    const struct block *blocks;
    int side;
};
/* The one nearest in size */
struct picture_view picture_of(int number, int side);
/* The name of an album that a picture was loaded for, else "", for a place of
 * this width. Only where the grid shows names. */
const char *picture_title(int number, int width);

/* A letter or a year as a picture of SMALL_SIDE: made by the first, in the
 * place of a picture not wanted now, and drawn from the second */
void picture_label_make(const char *label);
struct picture_view picture_of_label(void);

#endif
