/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the games draw on. They draw a little at a time and at any moment, so
 * it is the framebuffer itself, also where that holds packed palette pixels
 * and the library composes its screens in strips of memory. */
#ifndef PUZZLES_SURFACE_H
#define PUZZLES_SURFACE_H

#include "lib/ui/ui.h"

#ifdef HAVE_LCD_PALETTE

void surface_fill(struct rect r, ui_color color);
void surface_dot(int x, int y, ui_color color, int opacity);

/* for (surface_open(box); surface_next(); ) draw with the library, always
 * the same, in `box`: it runs once for each strip of it */
void surface_open(struct rect box);
bool surface_next(void);

/* Rows of the framebuffer, and back */
void surface_read(struct rect r, fb_data *pixels, int stride);
void surface_write(struct rect r, const fb_data *pixels, int stride);

/* Inside a screen's draw(): what is in the framebuffer, on the strip */
void surface_show(struct rect r);
/* The heap was emptied: take from it what drawing needs */
void surface_new_heap(void);

#else

static inline void surface_fill(struct rect r, ui_color color)
{
    ui_fill(r, color);
}

static inline void surface_dot(int x, int y, ui_color color, int opacity)
{
    ui_fill_alpha((struct rect){ x, y, 1, 1 }, color, opacity);
}

static inline void surface_new_heap(void) {}

/* The library draws in the framebuffer: once is enough */
extern bool surface_drawn;

static inline void surface_open(struct rect box)
{
    surface_drawn = !ui_visible(box);
}

static inline bool surface_next(void)
{
    bool draw = !surface_drawn;

    surface_drawn = true;
    return draw;
}

void surface_read(struct rect r, fb_data *pixels, int stride);

static inline void surface_write(struct rect r, const fb_data *pixels,
                                 int stride)
{
    ui_image(r, pixels, stride);
}

#endif

#endif
