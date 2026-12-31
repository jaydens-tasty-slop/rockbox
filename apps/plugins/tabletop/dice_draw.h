/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Draws a die as a shaded solid with its numbers or spots on it. */
#ifndef DICE_DRAW_H
#define DICE_DRAW_H

#include "dice_set.h"
#include "dice_solid.h"
#include "dice_polygon.h"

struct die_view {
    enum die_kind kind;
    int value;                  /* what the side to the viewer says in the
                                 * end; 0: its highest */
    struct turn turn;
    struct spot middle;         /* 1/16 px */
    int radius;                 /* the same: what a die needs in its place */
    int fade;                   /* percent, into the surface behind it */
};

/* How it lies when it shows its value, turned a little by `spin` */
struct turn die_at_rest(enum die_kind kind, int value, int spin);
void die_draw(const struct die_view *view);

#endif
