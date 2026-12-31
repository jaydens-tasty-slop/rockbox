/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The index of the smallest cards, set by hand: 7 pixels high. */
#ifndef CARDS_CARD_PIXELS_H
#define CARDS_CARD_PIXELS_H

#include "card.h"

/* `rows`: the lines one after the other, '#' for a pixel */
struct pixel_glyph { uint8_t width; const char *rows; };

extern const struct pixel_glyph rank_pixels[RANKS];
extern const struct pixel_glyph suit_pixels[SUITS];

#endif
