/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What Dew Point looks like: the garden, what grows in it and the drop. */
#ifndef DEWPOINT_GARDEN_H
#define DEWPOINT_GARDEN_H

#include "lib/ui/ui.h"
#include "climb.h"

/* The world's height that fits on the screen */
#define VIEW_HEIGHT (LCD_HEIGHT * WORLD_WIDTH / LCD_WIDTH)

/* A new game: nothing is on the screen yet */
void garden_begin(void);
/* After each step of the game: the drop's shape and the splashes */
void garden_step(const struct climb *climb, int steering);
/* Ask for what has changed on the screen since the last call */
void garden_redraw(const struct climb *climb);
void garden_draw(const struct climb *climb);

/* The start screen's picture: the drop over a leaf */
void garden_picture(struct rect r);

#endif
