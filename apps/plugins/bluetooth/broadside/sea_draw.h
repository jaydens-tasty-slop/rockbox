/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Pictures of ships and shots in a board's squares */
#ifndef BROADSIDE_SEA_DRAW_H
#define BROADSIDE_SEA_DRAW_H

#include "lib/ui/ui.h"
#include "sea.h"

/* The part of ship `index` in its i-th square */
void draw_hull(struct rect square, int index, struct ship ship, int i,
               ui_color color);
void draw_hit(struct rect square);
void draw_miss(struct rect square);
/* The five ships in a row, those sunk crossed out */
void draw_fleet_state(struct rect r, const bool *sunk);

#endif /* BROADSIDE_SEA_DRAW_H */
