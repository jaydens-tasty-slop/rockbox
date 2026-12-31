/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "sand.h"
#include "lib/tilt/angle.h"

/* Gravity points to one of 8 cells around. In between, the two on both
 * sides take turns, so that the sand's surface settles at any angle. */
static const struct { signed char x, y; } around[8] = {
    { 1, 0 }, { 1, 1 }, { 0, 1 }, { -1, 1 },
    { -1, 0 }, { -1, -1 }, { 0, -1 }, { 1, -1 },
};
#define SECTOR DEGREES(45)

/* It rests when the player lies as flat as this: about 3 degrees */
#define FLAT  50
/* From this on, about 30 degrees, it falls at full speed */
#define STEEP 500

/* Most a grain falls in one step, in cells */
#define PASSES 2

static void mark(struct sand *sand, int x, int y)
{
    sand->changed.left = smaller(sand->changed.left, x);
    sand->changed.right = larger(sand->changed.right, x);
    sand->changed.top = smaller(sand->changed.top, y);
    sand->changed.bottom = larger(sand->changed.bottom, y);
}

void sand_drawn(struct sand *sand)
{
    sand->changed.left = SAND_COLUMNS;
    sand->changed.top = SAND_ROWS;
    sand->changed.right = sand->changed.bottom = -1;
}

static void swap(struct sand *sand, int x, int y, int to_x, int to_y)
{
    uint8_t cell = sand->cells[y][x];

    sand->cells[y][x] = sand->cells[to_y][to_x];
    sand->cells[to_y][to_x] = cell;
    mark(sand, x, y);
    mark(sand, to_x, to_y);
}

/* The frame's rim is solid, so a grain always has cells around it */
static bool is_free(const struct sand *sand, int x, int y, int direction)
{
    return sand->cells[y + around[direction].y][x + around[direction].x] ==
           SAND_EMPTY;
}

static bool is_grain(uint8_t cell)
{
    return cell != SAND_EMPTY && cell != SAND_SOLID;
}

static unsigned next_random(struct sand *sand)
{
    sand->random ^= sand->random << 13;
    sand->random ^= sand->random >> 17;
    sand->random ^= sand->random << 5;
    return sand->random;
}

/* ---- the scenes ---- */

static void fill(struct sand *sand, int x, int y, int w, int h, uint8_t cell)
{
    for (int row = larger(y, 0); row < smaller(y + h, SAND_ROWS); row++)
        for (int column = larger(x, 0);
             column < smaller(x + w, SAND_COLUMNS); column++)
            sand->cells[row][column] = cell;
}

static void add_rim(struct sand *sand)
{
    fill(sand, 0, 0, SAND_COLUMNS, 1, SAND_SOLID);
    fill(sand, 0, SAND_ROWS - 1, SAND_COLUMNS, 1, SAND_SOLID);
    fill(sand, 0, 0, 1, SAND_ROWS, SAND_SOLID);
    fill(sand, SAND_COLUMNS - 1, 0, 1, SAND_ROWS, SAND_SOLID);
}

/* The glass narrows to a neck of a few cells in the middle */
static void add_hourglass(struct sand *sand)
{
    enum { NECK = 3, BULB = SAND_COLUMNS / 2 - 5 };

    for (int y = 1; y < SAND_ROWS - 1; y++) {
        int off = y < SAND_ROWS / 2 ? SAND_ROWS / 2 - 1 - y
                                    : y - SAND_ROWS / 2;
        int half = smaller(NECK - 1 + larger(off - 2, 0) * 6 / 5, BULB);

        fill(sand, 0, y, SAND_COLUMNS / 2 - half, 1, SAND_SOLID);
        fill(sand, SAND_COLUMNS / 2 + half, y, SAND_COLUMNS, 1, SAND_SOLID);
    }
}

static void add_shelves(struct sand *sand)
{
    for (int i = 0; i < 4; i++) {
        int y = SAND_ROWS * (2 * i + 3) / 11;
        bool from_left = i % 2 == 0;

        for (int x = 0; x < SAND_COLUMNS * 2 / 3; x++)
            fill(sand, from_left ? x : SAND_COLUMNS - 1 - x, y + x / 5, 1, 2,
                 SAND_SOLID);
    }
}

static void add_pegs(struct sand *sand)
{
    for (int row = 0; row < 5; row++)
        for (int x = row % 2 ? 6 : 12; x < SAND_COLUMNS - 4; x += 12)
            fill(sand, x, SAND_ROWS / 3 + row * 9, 3, 3, SAND_SOLID);
}

/* Coloured layers in what is free of the upper part */
static void pour(struct sand *sand, int rows)
{
    int top = 2, layer = larger(rows / SAND_COLORS, 1);

    for (int i = 0; i < SAND_COLORS * layer; i++)
        for (int x = 1; x < SAND_COLUMNS - 1; x++)
            if (sand->cells[top + i][x] == SAND_EMPTY)
                sand->cells[top + i][x] = 1 + i / layer * SAND_SHADES +
                                          next_random(sand) % SAND_SHADES;
}

void sand_begin(struct sand *sand, enum sand_scene scene, unsigned seed)
{
    static void (*const builders[SCENE_COUNT])(struct sand *) = {
        [SCENE_HOURGLASS] = add_hourglass, [SCENE_SHELVES] = add_shelves,
        [SCENE_PEGS] = add_pegs,
    };
    static const uint8_t rows[SCENE_COUNT] = {
        [SCENE_FRAME] = SAND_ROWS / 3, [SCENE_HOURGLASS] = SAND_ROWS / 3,
        [SCENE_SHELVES] = 12, [SCENE_PEGS] = 20,
    };

    *sand = (struct sand){ .random = seed | 1, .direction = 2, .between = 0 };
    add_rim(sand);
    if (builders[scene])
        builders[scene](sand);
    pour(sand, rows[scene]);
    sand_drawn(sand);
}

/* ---- falling ---- */

static void fall(struct sand *sand, int x, int y, int direction)
{
    /* which side a grain slides off to is left to chance */
    int side = next_random(sand) & 1 ? 1 : 7;

    for (int i = 0; i < 3; i++) {
        int to = i == 0 ? direction : (direction + (i == 1 ? side
                                                           : 8 - side)) % 8;

        if (is_free(sand, x, y, to)) {
            swap(sand, x, y, x + around[to].x, y + around[to].y);
            sand->moved++;
            return;
        }
    }
}

/* Over all the cells, those farthest down first: then each grain finds the
 * place of the one before it free, and falls once */
static void let_fall(struct sand *sand, int direction)
{
    bool from_bottom = around[direction].y > 0;
    bool from_right = around[direction].x > 0 ||
                      (around[direction].x == 0 && next_random(sand) & 1);

    for (int i = 1; i < SAND_ROWS - 1; i++) {
        int y = from_bottom ? SAND_ROWS - 1 - i : i;

        for (int k = 1; k < SAND_COLUMNS - 1; k++) {
            int x = from_right ? SAND_COLUMNS - 1 - k : k;

            if (is_grain(sand->cells[y][x]))
                fall(sand, x, y, direction);
        }
    }
}

void sand_step(struct sand *sand, int gravity_x, int gravity_y)
{
    struct polar gravity = to_polar(gravity_x, gravity_y);
    int angle = (gravity.angle + DEGREES(360)) % DEGREES(360);

    sand->moved = 0;
    sand->steps++;
    if (gravity.length < FLAT)
        return;
    sand->direction = angle / SECTOR % 8;
    sand->between = angle % SECTOR;
    for (int i = 0; i < PASSES; i++) {
        int chance = next_random(sand) >> 8 & 0xfff;
        bool next = sand->between * 4 > (int)(next_random(sand) >> 8) %
                                        (SECTOR * 4);

        if (chance * STEEP < smaller(gravity.length, STEEP) * 4096)
            let_fall(sand, (sand->direction + next) % 8);
    }
}

void sand_shake(struct sand *sand)
{
    /* each grain changes places with a cell a few away, if it can */
    for (int i = 0; i < SAND_ROWS * SAND_COLUMNS / 3; i++) {
        unsigned chance = next_random(sand);
        int x = 1 + (chance >> 4) % (SAND_COLUMNS - 2);
        int y = 1 + (chance >> 12) % (SAND_ROWS - 2);
        int direction = chance >> 29, reach = 1 + (chance >> 25 & 3);

        for (int k = 0; k < reach && is_grain(sand->cells[y][x]); k++) {
            int to_x = x + around[direction].x, to_y = y + around[direction].y;

            if (sand->cells[to_y][to_x] == SAND_SOLID)
                break;
            swap(sand, x, y, to_x, to_y);
            x = to_x;
            y = to_y;
        }
    }
}

int sand_grains(const struct sand *sand)
{
    int count = 0;

    for (int y = 0; y < SAND_ROWS; y++)
        for (int x = 0; x < SAND_COLUMNS; x++)
            count += is_grain(sand->cells[y][x]);
    return count;
}
