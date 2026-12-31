/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The cards on the table, and their movement. A game never moves a card: when
 * its state has changed it says where every card lies now, and those that lay
 * elsewhere slide there, turning over on the way if they have to:
 *
 *     card_table_begin();
 *     card_table_put(piece, card, x, y, face_up);     (each, bottom ones first)
 *     card_table_end();
 *
 * The game's state is always ahead of what is seen, so nothing waits for a
 * card to arrive: another change sends it on from where it is. */
#ifndef CARDS_CARD_TABLE_H
#define CARDS_CARD_TABLE_H

#include "card_art.h"

#define PIECES_MAX 64           /* a piece is a card on the table; games number
                                 * them as they like */

/* The size of the cards; it clears the table */
void card_table_init(int card_width, int card_height);
struct rect card_table_card_size(void);         /* at 0, 0 */

void card_table_begin(void);
void card_table_put(int piece, card_t card, int x, int y, bool face_up);
void card_table_end(void);

/* Between begin and end: the piece sets off `ticks` later than the others */
void card_table_delay(int piece, int ticks);
/* Between begin and end, before it is put: the piece comes from there, face
 * down. A new piece without this is where it belongs at once. */
void card_table_enter_from(int piece, int x, int y);

/* A picked piece is drawn above the others, moved by the lift */
void card_table_pick(int piece);
void card_table_unpick_all(void);
void card_table_lift(int dx, int dy);
/* A small shake: this card can't go anywhere */
void card_table_shake(int piece);

/* Where a piece is seen now */
struct rect card_table_seen(int piece);
bool card_table_is_moving(void);
bool card_table_has_arrived(int piece);
/* All cards are where they belong at once: the player doesn't wait */
void card_table_arrive(void);

void card_table_draw(void);

#endif
