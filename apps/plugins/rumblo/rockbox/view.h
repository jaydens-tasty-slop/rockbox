/* RUMBLO rendering: the 320x240 arena shrunk to 128x96, or to 240x180 above
 * the on-screen pad (LGPL-3.0). */
#ifndef RUMBLO_VIEW_H
#define RUMBLO_VIEW_H

#include "game.h"

/* the view's size over the arena's */
#ifdef HAVE_ONSCREEN_PAD
#define VIEW_NUM 3
#define VIEW_DEN 4
#else
#define VIEW_NUM 2
#define VIEW_DEN 5
#endif
#define VIEW_W (ARENA_W * VIEW_NUM / VIEW_DEN)
#define VIEW_H (ARENA_H * VIEW_NUM / VIEW_DEN)
#define BAND_H 12   /* it is drawn in bands of this many rows */

typedef unsigned short pixel_t; /* the LCD pixel format, via view_init() */

/* pack(r, g, b) converts to the LCD pixel format. */
void view_init(pixel_t (*pack)(int r, int g, int b));
/* Draw the view's rows y to y + BAND_H of a map screen (assets.h SCREEN_*). */
void view_screen(pixel_t *band, int y, int screen);
/* Add the parts of the fighters, shields and weapons in those rows. */
void view_fighters(pixel_t *band, int y, const struct game *g);

#endif
