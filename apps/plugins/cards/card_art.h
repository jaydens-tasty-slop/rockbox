/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Drawing the deck. Everything on a card is drawn by code for the size it is
 * needed in; under CARD_TINY px wide by hand-set pixels, because nothing
 * smooth can be read there. A game uses one size. */
#ifndef CARDS_CARD_ART_H
#define CARDS_CARD_ART_H

#include "lib/ui/ui.h"
#include "card.h"
#include "card_shapes.h"

#define CARD_TINY 24            /* narrower cards have the pixel design */

/* The room for the drawings, in one file of the game: enough for cards up to
 * this width */
#define CARD_ART_ROOM(max_width) \
    struct shape_pixel card_art_pixels[5 * (max_width) * (max_width)]; \
    const int card_art_pixels_count = 5 * (max_width) * (max_width)
extern struct shape_pixel card_art_pixels[];
extern const int card_art_pixels_count;

/* Call it before drawing, and when the size changes */
void card_art_init(int width, int height);
/* Call it when the light or dark look may have changed */
void card_art_mix_colors(void);
/* Blue diamonds and green clubs, so that no two suits have one colour */
void card_art_set_four_colors(bool on);

/* How much of a card's top (or left) shows what it is */
int card_index_height(void);
int card_index_width(void);

/* A card whose top left is at x, y. `width_percent` under 100: it is being
 * turned over and seen from the side. */
void card_draw(int x, int y, card_t card, bool face_up, int width_percent);
/* The card for speech, added to `text`: "7 H", "queen S" */
void card_add_words(char *text, size_t size, card_t card);
/* The place for a card where none is; `suit` -1: any */
void card_draw_slot(int x, int y, int suit);
/* A frame around cards, for what is picked or pointed at */
void card_draw_frame(struct rect r, ui_color color);

/* The cloth the cards lie on */
ui_color card_table_color(void);

#endif
