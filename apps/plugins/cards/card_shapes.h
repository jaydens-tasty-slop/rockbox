/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The deck's drawings as shapes, and turning them into pixels of any size. */
#ifndef CARDS_CARD_SHAPES_H
#define CARDS_CARD_SHAPES_H

#include "card.h"

enum shape_color {
    SHAPE_NONE,                 /* nothing; as a part: cuts a hole */
    SHAPE_INK,                  /* the suit's colour */
    SHAPE_GOLD,
    SHAPE_SKIN,
};

/* Coordinates are hundredths of the drawing's height. A later part lies over
 * an earlier one. */
struct shape_part {
    uint8_t kind;               /* enum part_kind (card_shapes.c) */
    uint8_t color;
    uint8_t x0, y0, x1, y1, x2, y2;
};

struct shape {
    const struct shape_part *parts;
    uint8_t part_count;
    uint8_t width;              /* its height is 100 */
};

extern const struct shape suit_shapes[SUITS];
extern const struct shape rank_shapes[RANKS];
extern const struct shape court_shapes[RANKS - JACK];   /* from the jack */

/* A pixel shows two colours, `share` fifteenths of `color` over `under`:
 * enough for smooth edges where up to two parts meet */
struct shape_pixel {
    uint8_t color : 2, under : 2, share : 4;
};

static inline int shape_width(const struct shape *shape, int height)
{
    return (shape->width * height + 50) / 100;
}

/* Fill shape_width() x height pixels */
void shape_rasterize(const struct shape *shape, int height,
                     struct shape_pixel *pixels);

#endif
