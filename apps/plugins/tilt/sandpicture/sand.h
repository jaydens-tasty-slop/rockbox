/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Sand Picture's sand: grains between two panes of glass, in a frame with
 * things in it. Plain C; tests/sand_test.c shakes it on a PC.
 *
 * Each cell of a grid is empty, solid or a grain: 1 + its colour times
 * SAND_SHADES + its shade. A grain
 * falls to the cell that gravity points to, or slides off to a side. */
#ifndef SANDPICTURE_SAND_H
#define SANDPICTURE_SAND_H

#include <stdbool.h>
#include <stdint.h>

#define SAND_COLUMNS 58
#define SAND_ROWS    76
#define SAND_COLORS  4
#define SAND_SHADES  2          /* of each colour: a grain keeps its own */

enum { SAND_EMPTY = 0, SAND_SOLID = 0xff };     /* else a grain */

enum sand_scene { SCENE_FRAME, SCENE_HOURGLASS, SCENE_SHELVES, SCENE_PEGS,
                  SCENE_COUNT };

struct sand {
    uint8_t cells[SAND_ROWS][SAND_COLUMNS];
    /* What has changed lies in these columns and rows. The drawing takes it
     * away: sand_drawn(). */
    struct { int left, top, right, bottom; } changed;
    unsigned random;
    int direction, between;     /* gravity: see sand_step() */
    unsigned steps;
    int moved;                  /* grains, in the last step */
};

void sand_begin(struct sand *sand, enum sand_scene scene, unsigned seed);

/* One step of 1/50 s. Gravity is along the glass, up to 1000: x to the right
 * and y down. Less makes it slower, and next to nothing lets it rest. */
void sand_step(struct sand *sand, int gravity_x, int gravity_y);

/* A shake: throws grains about, and mixes them */
void sand_shake(struct sand *sand);

/* All that has changed is on the screen */
void sand_drawn(struct sand *sand);

int sand_grains(const struct sand *sand);

#endif
