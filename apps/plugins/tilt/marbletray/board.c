/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <stdlib.h>
#include "board.h"
#include "lib/tilt/angle.h"

/* At 15 degrees the marble gains 6 cells a second in each second */
#define ACCELERATION(lean) ((lean) * 27 / 256)
#define MAX_LEAN  DEGREES(30)
#define MAX_SPEED (CELL / 12)           /* far less than a wall is thick */
#define FRICTION  96                    /* a 96th of the speed each step */

/* A wall gives back a third of the speed */
#define BOUNCE    340
/* Slower than this it leans on the wall and isn't said to hit it */
#define HIT_SPEED (CELL / 120)

/* Geometry is worked out in 1/1024 of a cell so that squares fit */
#define FINER     64
#define PER_CELL  1024
#define TO_GEOMETRY(thousandths) ((thousandths) * PER_CELL / 1000)

int cell_x(int cell)
{
    return cell % TRAY_COLUMNS * CELL + CELL / 2;
}

int cell_y(int cell)
{
    return cell / TRAY_COLUMNS * CELL + CELL / 2;
}

int hole_x(const struct tray_level *level, int hole)
{
    return level->holes[hole][0] * (CELL / 8);
}

int hole_y(const struct tray_level *level, int hole)
{
    return level->holes[hole][1] * (CELL / 8);
}

bool wall_right_of(const struct tray_level *level, int column, int row)
{
    if (row < 0 || row >= TRAY_ROWS)
        return false;
    if (column < 0 || column >= TRAY_COLUMNS - 1)
        return true;
    return level->right[row] >> column & 1;
}

bool wall_below(const struct tray_level *level, int column, int row)
{
    if (column < 0 || column >= TRAY_COLUMNS)
        return false;
    if (row < 0 || row >= TRAY_ROWS - 1)
        return true;
    return level->below[row] >> column & 1;
}

/* ---- walls ---- */

/* The marble's middle is at dx, dy from the nearest point of a wall. Push it
 * out and turn its speed. true: it hit the wall. */
static bool push_out(struct marble *marble, int dx, int dy)
{
    const int reach = TO_GEOMETRY(MARBLE_RADIUS + WALL_RADIUS);
    int squared = dx * dx + dy * dy, distance, into;

    if (squared >= reach * reach || squared == 0)
        return false;
    distance = larger(ui_square_root(squared), 1);
    marble->x += dx * (reach - distance) / distance * FINER;
    marble->y += dy * (reach - distance) / distance * FINER;

    into = -(marble->speed_x * dx + marble->speed_y * dy) / distance;
    if (into <= 0)
        return false;
    marble->speed_x += into * (1000 + BOUNCE) / 1000 * dx / distance;
    marble->speed_y += into * (1000 + BOUNCE) / 1000 * dy / distance;
    return into > HIT_SPEED;
}

/* The walls right of a cell and under it: from corner to corner */
static bool meet_walls_of(const struct tray_level *level,
                          struct marble *marble, int column, int row)
{
    int left = column * PER_CELL, top = row * PER_CELL;
    int right = left + PER_CELL, bottom = top + PER_CELL;
    bool hit = false;

    if (wall_right_of(level, column, row)) {
        int y = marble->y / FINER;

        hit |= push_out(marble, marble->x / FINER - right,
                        y - ui_clamp(y, top, bottom));
    }
    if (wall_below(level, column, row)) {
        int x = marble->x / FINER;

        hit |= push_out(marble, x - ui_clamp(x, left, right),
                        marble->y / FINER - bottom);
    }
    return hit;
}

static bool meet_walls(const struct tray_level *level, struct marble *marble)
{
    int column = marble->x / CELL, row = marble->y / CELL;
    bool hit = false;

    for (int y = row - 1; y <= row + 1; y++)
        for (int x = column - 1; x <= column + 1; x++)
            hit |= meet_walls_of(level, marble, x, y);
    return hit;
}

/* ---- */

static bool is_within(const struct marble *marble, int x, int y,
                      int thousandths)
{
    int dx = (marble->x - x) / FINER, dy = (marble->y - y) / FINER;
    int reach = TO_GEOMETRY(thousandths);

    return abs(dx) < PER_CELL && abs(dy) < PER_CELL &&
           dx * dx + dy * dy < reach * reach;
}

static int next_speed(int speed, int lean)
{
    speed += ACCELERATION(ui_clamp(lean, -MAX_LEAN, MAX_LEAN));
    speed -= speed / FRICTION;
    return ui_clamp(speed, -MAX_SPEED, MAX_SPEED);
}

enum marble_fate marble_step(const struct tray_level *level,
                             struct marble *marble, int lean_x, int lean_y)
{
    bool hit;

    marble->speed_x = next_speed(marble->speed_x, lean_x);
    marble->speed_y = next_speed(marble->speed_y, lean_y);
    marble->x += marble->speed_x;
    marble->y += marble->speed_y;
    hit = meet_walls(level, marble);

    for (int i = 0; i < level->hole_count; i++)
        if (is_within(marble, hole_x(level, i), hole_y(level, i),
                      HOLE_CATCHES))
            return IN_HOLE;
    if (is_within(marble, cell_x(level->goal), cell_y(level->goal),
                  GOAL_CATCHES))
        return AT_GOAL;
    return hit ? HITS_WALL : ROLLS;
}
