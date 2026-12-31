/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Marble Tray's rules: a marble on a tilted tray with walls and holes. Plain
 * C, with no drawing: tests/make_levels.c makes the trays on a PC and rolls a
 * marble through each of them with this same code.
 *
 * A tray is 8 x 9 cells. Places are in 1/65536 of a cell. */
#ifndef MARBLETRAY_BOARD_H
#define MARBLETRAY_BOARD_H

#include <stdbool.h>
#include <stdint.h>

#define TRAY_COLUMNS 8
#define TRAY_ROWS    9
#define CELL         65536

/* Sizes, in thousandths of a cell */
#define MARBLE_RADIUS 230
#define WALL_RADIUS   70                /* half a wall's thickness */
#define HOLE_RADIUS   250
/* The marble falls when its middle is this near to the hole's */
#define HOLE_CATCHES  240
#define GOAL_CATCHES  240

#define MAX_HOLES     10

struct tray_level {
    uint8_t right[TRAY_ROWS];           /* bit x: a wall right of cell x */
    uint8_t below[TRAY_ROWS];           /* and one under it */
    uint8_t start, goal;                /* cells: row * 8 + column */
    uint8_t hole_count;
    uint8_t holes[MAX_HOLES][2];        /* x, y in eighths of a cell */
    uint16_t par;                       /* steps a careful player takes */
};

extern const struct tray_level tray_levels[];
extern const int tray_level_count;

struct marble { int x, y, speed_x, speed_y; };

enum marble_fate { ROLLS, HITS_WALL, IN_HOLE, AT_GOAL };

/* The middle of a cell */
int cell_x(int cell);
int cell_y(int cell);
int hole_x(const struct tray_level *level, int hole);
int hole_y(const struct tray_level *level, int hole);

/* The tray's rim counts as walls: column -1 is left of it, row -1 above */
bool wall_right_of(const struct tray_level *level, int column, int row);
bool wall_below(const struct tray_level *level, int column, int row);

/* One step of 1/50 s. The lean is in hundredths of a degree. */
enum marble_fate marble_step(const struct tray_level *level,
                             struct marble *marble, int lean_x, int lean_y);

#endif
