/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Obbo: a plump little thing with two trumpets for ears, which hears all and
 * says it again. Its name is the same forwards and backwards, like an echo.
 * This is what it looks like in the pose that pose.h has it in. */
#ifndef SAY_AGAIN_OBBO_H
#define SAY_AGAIN_OBBO_H

#include "space.h"

/* Work out where everything is, from the present pose */
void obbo_place(void);
void obbo_draw(void);
/* Before it is drawn, for the players that show few colours at a time */
void obbo_tell_colors(void);
/* The part of the screen it takes, with its shadow */
struct rect obbo_bounds(void);

/* How tall it is with its ears up, in units, for the camera */
#define OBBO_HEIGHT 1950

enum obbo_part { OBBO_NOTHING, OBBO_HEAD, OBBO_BELLY, OBBO_FEET, OBBO_PARTS };
/* What is at a place on the screen, in pixels */
enum obbo_part obbo_part_at(int x, int y);
/* The top of its head, for what rises from it; in pixels */
struct spot obbo_crown(void);

#endif
