/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What Marble Tray looks like: a wooden tray and a glass marble. */
#ifndef MARBLETRAY_TRAY_H
#define MARBLETRAY_TRAY_H

#define TEXTS_FOR_marbletray
#include "lib/ui/ui.h"
#include "board.h"
#include "plugintexts/tilt.h"

/* What the screen shows besides the level */
struct tray_view {
    const struct tray_level *level;
    struct marble marble;
    int sunk;                   /* 0: on the tray; TRAY_SUNK: out of sight */
    int number;                 /* of the level, from 1 */
    char time[12];
};
#define TRAY_SUNK 16

/* A marble that hasn't moved yet, and nothing on the screen */
void tray_begin(const struct tray_view *view);
/* The marble turns as it rolls; after each step */
void tray_roll(const struct tray_view *view);
/* Ask for what has changed on the screen since the last call */
void tray_redraw(const struct tray_view *view);
void tray_draw(const struct tray_view *view);

/* "Level 3" */
void level_name(char *text, size_t size, int number);

/* The start screen's picture */
void tray_picture(struct rect r);

/* "2 of 3" as filled and empty circles, in the middle of r */
void tray_points(struct rect r, int points);

#endif
