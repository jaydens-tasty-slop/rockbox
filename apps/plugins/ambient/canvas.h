/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The canvas: a small picture that shows over the whole screen. Between its
 * dots the colours run into each other, and they are dithered, so skies and
 * glows are smooth, and a scene works out only a small part of the pixels.
 * What must be sharp is drawn over it with lib/ui/ui_draw.h.
 *
 * It holds either colours (paint) or one number for each dot (level), which
 * a palette turns into colours. A palette that changes quickly makes sharp
 * edges between smooth levels: flames, drops of wax, folds. */
#ifndef AMBIENT_CANVAS_H
#define AMBIENT_CANVAS_H

#include "lib/ui/ui.h"

/* Screen pixels to a dot, each way */
#define CANVAS_SCALE (UI_SMALL ? 2 : 4)
#define CANVAS_W     (LCD_WIDTH / CANVAS_SCALE)
#define CANVAS_H     (LCD_HEIGHT / CANVAS_SCALE)

struct paint { uint8_t red, green, blue; };

extern union canvas {
    struct paint paint[CANVAS_H][CANVAS_W];
    uint8_t level[CANVAS_H][CANVAS_W];
} canvas;

static inline struct paint paint_of(ui_color color)
{
    return (struct paint){ color >> 16, color >> 8, color };
}

static inline int light_sum(int dot, int light, int strength)
{
    int sum = dot + light * strength / 256;

    return sum < 0 ? 0 : MIN(sum, 255);
}

/* A strength below 0 takes light away */
static inline void paint_add(struct paint *dot, struct paint light,
                             int strength)
{
    dot->red   = light_sum(dot->red, light.red, strength);
    dot->green = light_sum(dot->green, light.green, strength);
    dot->blue  = light_sum(dot->blue, light.blue, strength);
}

/* ---- colours: places and sizes are in screen pixels ---- */

/* Rows top..bottom - 1 from the first colour to the last, evenly */
void canvas_gradient(int top, int bottom, const ui_color *colors, int count);
/* Light that fades out from a point; strength 256 is all of `color` */
void canvas_glow(int x, int y, int radius, ui_color color, int strength);
/* The same strength all over, with a soft edge: a light out of focus */
void canvas_disc(int x, int y, int radius, ui_color color, int strength);
void canvas_draw(void);

/* ---- levels ---- */

struct palette_stop { uint8_t level; ui_color color; };
/* The first stop is for level 0, the last for 255 */
void canvas_set_palette(const struct palette_stop *stops);
void canvas_draw_levels(void);

#endif
