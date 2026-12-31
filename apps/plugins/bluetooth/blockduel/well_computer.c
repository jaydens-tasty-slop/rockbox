/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The computer tries every way to drop the piece and takes the tidiest well */
#include "well.h"

/* The weights are the well-known ones for this game: few holes, low and even
 * columns, and lines */
#define FOR_LINES       76
#define AGAINST_HEIGHT  51
#define AGAINST_HOLES   66
#define AGAINST_STEPS   18

static int column_height(const struct well *well, int x)
{
    int y = 0;

    while (y < WELL_HEIGHT && well->squares[y][x] == WELL_EMPTY)
        y++;
    return WELL_HEIGHT - y;
}

static int column_holes(const struct well *well, int x)
{
    int holes = 0;

    for (int y = WELL_HEIGHT - column_height(well, x); y < WELL_HEIGHT; y++)
        holes += well->squares[y][x] == WELL_EMPTY;
    return holes;
}

static int tidiness(const struct well *well)
{
    int sum = 0, before = column_height(well, 0);

    for (int x = 0; x < WELL_WIDTH; x++)
    {
        int height = column_height(well, x);
        int step = height > before ? height - before : before - height;
        sum -= height * AGAINST_HEIGHT + step * AGAINST_STEPS
             + column_holes(well, x) * AGAINST_HOLES;
        before = height;
    }
    return sum;
}

struct piece well_best_place(const struct well *well)
{
    static struct well tried;           /* not on a plugin's small stack */
    struct piece best = well->piece;
    int best_value = -1000000;

    for (int i = 0; i < figure_turns(well->piece.figure) * WELL_WIDTH; i++)
    {
        int value;
        tried = *well;
        tried.threat = 0;
        tried.piece.turn = i / WELL_WIDTH;
        tried.piece.x = i % WELL_WIDTH;
        tried.piece.y = 2;              /* room for every turn */
        if (!well_fits(&tried, &tried.piece))
            continue;
        struct piece place = tried.piece;
        tried.piece = well_resting(&tried);
        value = well_land(&tried).cleared * FOR_LINES + tidiness(&tried);
        if (value > best_value)
        {
            best_value = value;
            best = place;
        }
    }
    return best;
}
