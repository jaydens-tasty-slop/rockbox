/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Makes Marble Tray's levels, and proves that each can be solved, on the PC:
 *
 *     make make_levels OUT=FOLDER && FOLDER/make_levels > ../marbletray/levels.c
 *
 * With CHECK_ONLY it is levels_test, which solves those in the game again.
 *
 * A level counts as solvable when a player that follows a way round the
 * holes gets the marble to the goal by the game's own rules, every time out
 * of several with a different tremble of the hand. That player only leans so
 * far (18 degrees), turns the hand no faster than a person (120 degrees a
 * second) and sees the marble 0.1 s late.
 *
 * Mazes are carved at random, some walls are taken out again for loops, holes
 * go beside the way and into dead ends, and what is too short, too long or
 * not solvable is thrown away. The levels are put in order by the time and
 * the holes. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../marbletray/board.h"
#include "lib/tilt/angle.h"

#define CELLS    (TRAY_COLUMNS * TRAY_ROWS)
#define LEVELS   32
#define TRIES    9              /* hands that must all solve a level */
#define MAX_TIME (50 * 90)

static unsigned seed = 20261222;

static int dice(int limit)
{
    seed = seed * 1103515245u + 12345;
    return (int)((seed >> 12 & 0xfffff) * (long long)limit >> 20);
}

/* ---- the way through: a net of points an eighth of a cell apart ---- */

#define NET_COLUMNS (TRAY_COLUMNS * 8 + 1)
#define NET_ROWS    (TRAY_ROWS * 8 + 1)
#define NET         (NET_COLUMNS * NET_ROWS)

static double cost_at[NET], cost_to[NET];
static int came_from[NET];
static struct { double x, y; } way[NET];
static int way_length;

static double distance_to_hole(const struct tray_level *level, double x,
                               double y)
{
    double nearest = 9;

    for (int i = 0; i < level->hole_count; i++)
        nearest = fmin(nearest, hypot(x - level->holes[i][0] / 8.0,
                                      y - level->holes[i][1] / 8.0));
    return nearest;
}

static double distance_to_wall(const struct tray_level *level, double x,
                               double y)
{
    double nearest = 9;

    for (int row = -1; row < TRAY_ROWS; row++)
        for (int column = -1; column < TRAY_COLUMNS; column++) {
            double near_x = fmax(column, fmin(column + 1, x));
            double near_y = fmax(row, fmin(row + 1, y));

            if (wall_right_of(level, column, row))
                nearest = fmin(nearest, hypot(x - column - 1, y - near_y));
            if (wall_below(level, column, row))
                nearest = fmin(nearest, hypot(x - near_x, y - row - 1));
        }
    return nearest;
}

/* What it costs to be at a point: more near a hole. Negative: the marble
 * can't be there, or falls. */
static double point_cost(const struct tray_level *level, double x, double y)
{
    double room = distance_to_wall(level, x, y) -
                  (MARBLE_RADIUS + WALL_RADIUS) / 1000.0;
    double margin = distance_to_hole(level, x, y) - HOLE_CATCHES / 1000.0;

    if (room < -0.05 || margin < 0.03)
        return -1;
    return 1 + (margin < 0.3 ? (0.3 - margin) * 30 : 0) +
           (room < 0.05 ? 0.3 : 0);
}

static int net_point(int cell)
{
    return (cell / TRAY_COLUMNS * 8 + 4) * NET_COLUMNS +
           cell % TRAY_COLUMNS * 8 + 4;
}

static void relax(int from, int to, double length, int *changed)
{
    double cost;

    if (cost_at[to] < 0)
        return;
    cost = cost_to[from] + length * (cost_at[from] + cost_at[to]) / 2;
    if (cost < cost_to[to] - 1e-9) {
        cost_to[to] = cost;
        came_from[to] = from;
        *changed = 1;
    }
}

/* Bellman and Ford's, sweeping over the net: simple, and quick enough */
static bool find_way(const struct tray_level *level)
{
    int start = net_point(level->start), goal = net_point(level->goal);
    int changed = 1;

    for (int i = 0; i < NET; i++) {
        cost_at[i] = point_cost(level, i % NET_COLUMNS / 8.0,
                                i / NET_COLUMNS / 8.0);
        cost_to[i] = 1e9;
    }
    cost_to[start] = 0;
    for (int sweep = 0; changed && sweep < 400; sweep++) {
        changed = 0;
        for (int k = 0; k < NET; k++) {
            int i = sweep % 2 ? NET - 1 - k : k;
            int x = i % NET_COLUMNS, y = i / NET_COLUMNS;

            if (cost_to[i] >= 1e9)
                continue;
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++)
                    if (x + dx >= 0 && x + dx < NET_COLUMNS && y + dy >= 0 &&
                        y + dy < NET_ROWS && (dx || dy))
                        relax(i, i + dy * NET_COLUMNS + dx,
                              dx && dy ? 1.414 : 1, &changed);
        }
    }
    if (cost_to[goal] >= 1e9)
        return false;
    way_length = 0;
    for (int i = goal; i != start; i = came_from[i])
        way_length++;
    for (int i = goal, k = way_length; k >= 0; k--, i = came_from[i]) {
        way[k].x = i % NET_COLUMNS / 8.0;
        way[k].y = i / NET_COLUMNS / 8.0;
        if (i == start)
            break;
    }
    return true;
}

/* ---- the player ---- */

#define DELAY 5

/* The next point to make for: as far along the way as a marble can see
 * without coming near a hole or a wall, but not far */
static int look_ahead(const struct tray_level *level, double x, double y,
                      int at)
{
    int target = at;

    for (int i = at + 1; i <= way_length && i < at + 9; i++) {
        for (int k = 1; k <= 8; k++) {
            double px = x + (way[i].x - x) * k / 8;
            double py = y + (way[i].y - y) * k / 8;

            if (point_cost(level, px, py) < 0)
                return target;
        }
        target = i;
    }
    return target;
}

static double turned(double lean, double wanted)
{
    wanted = fmax(-1800, fmin(1800, wanted));
    return lean + fmax(-240, fmin(240, wanted - lean));
}

/* The steps it takes; -1: it fell or gave up */
static int play(const struct tray_level *level, int boldness)
{
    struct marble marble = { cell_x(level->start), cell_y(level->start),
                             0, 0 };
    struct marble seen[DELAY];
    double lean_x = 0, lean_y = 0;
    int at = 0;

    for (int i = 0; i < DELAY; i++)
        seen[i] = marble;
    for (int step = 1; step < MAX_TIME; step++) {
        struct marble now = seen[step % DELAY];
        double x = now.x / (double)CELL, y = now.y / (double)CELL;
        double best = 9;
        int target;
        enum marble_fate fate;

        seen[step % DELAY] = marble;
        for (int i = at > 8 ? at - 8 : 0; i <= way_length && i < at + 16; i++)
            if (hypot(way[i].x - x, way[i].y - y) < best) {
                best = hypot(way[i].x - x, way[i].y - y);
                at = i;
            }
        target = look_ahead(level, x, y, at);
        lean_x = turned(lean_x, (way[target].x - x) * boldness -
                                now.speed_x * 0.75 + dice(120) - 60);
        lean_y = turned(lean_y, (way[target].y - y) * boldness -
                                now.speed_y * 0.75 + dice(120) - 60);
        fate = marble_step(level, &marble, (int)lean_x, (int)lean_y);
        if (fate == IN_HOLE)
            return -1;
        if (fate == AT_GOAL)
            return step;
    }
    return -1;
}

/* The steps a careful player takes on average, -1: not solvable for all */
static int solve(const struct tray_level *level)
{
    static const int boldness[] = { 2600, 2000, 1500, 1100, 800 };

    if (!find_way(level))
        return -1;
    for (int b = 0; b < 5; b++) {
        int total = 0, tries = 0;

        while (tries < TRIES) {
            int steps = play(level, boldness[b]);

            if (steps < 0)
                break;
            total += steps;
            tries++;
        }
        if (tries == TRIES)
            return total / TRIES;
    }
    return -1;
}

#ifdef CHECK_ONLY
int main(void)
{
    int solved = 0;

    for (int i = 0; i < tray_level_count; i++) {
        int steps = solve(&tray_levels[i]);

        printf("tray %2d: %d holes, par %2d.%d s, solved in %2d.%d s\n",
               i + 1, tray_levels[i].hole_count, tray_levels[i].par / 50,
               tray_levels[i].par % 50 / 5, steps / 50, steps % 50 / 5);
        solved += steps > 0;
    }
    printf("%d of %d solved, %d times each\n", solved, tray_level_count,
           TRIES);
    return solved != tray_level_count;
}
#else

/* ---- making a tray ---- */

struct recipe { int loops, min_way, max_way, way_holes, end_holes, inset; };

static bool visited[CELLS];

static void open_wall(struct tray_level *level, int cell, int direction)
{
    int column = cell % TRAY_COLUMNS, row = cell / TRAY_COLUMNS;

    if (direction == 0)
        level->right[row] &= ~(1 << column);
    else if (direction == 1)
        level->below[row] &= ~(1 << column);
    else if (direction == 2)
        level->right[row] &= ~(1 << (column - 1));
    else
        level->below[row - 1] &= ~(1 << column);
}

static int neighbour(int cell, int direction)
{
    static const int dx[] = { 1, 0, -1, 0 }, dy[] = { 0, 1, 0, -1 };
    int column = cell % TRAY_COLUMNS + dx[direction];
    int row = cell / TRAY_COLUMNS + dy[direction];

    if (column < 0 || column >= TRAY_COLUMNS || row < 0 || row >= TRAY_ROWS)
        return -1;
    return row * TRAY_COLUMNS + column;
}

static void carve(struct tray_level *level, int cell)
{
    int first = dice(4), turn = dice(2) ? 1 : 3;

    visited[cell] = true;
    for (int i = 0; i < 4; i++) {
        int direction = (first + i * turn) % 4;
        int next = neighbour(cell, direction);

        if (next < 0 || visited[next])
            continue;
        open_wall(level, cell, direction);
        carve(level, next);
    }
}

static int openings(const struct tray_level *level, int cell)
{
    int column = cell % TRAY_COLUMNS, row = cell / TRAY_COLUMNS;

    return !wall_right_of(level, column, row) +
           !wall_right_of(level, column - 1, row) +
           !wall_below(level, column, row) +
           !wall_below(level, column, row - 1);
}

static void add_hole(struct tray_level *level, int x, int y)
{
    if (level->hole_count == MAX_HOLES)
        return;
    level->holes[level->hole_count][0] = x;
    level->holes[level->hole_count][1] = y;
    level->hole_count++;
}

/* Beside the way through a cell, which goes straight on there */
static bool add_hole_beside(struct tray_level *level, int cell, int inset)
{
    int column = cell % TRAY_COLUMNS, row = cell / TRAY_COLUMNS;
    bool level_way = wall_below(level, column, row) &&
                     wall_below(level, column, row - 1);
    bool upright_way = wall_right_of(level, column, row) &&
                       wall_right_of(level, column - 1, row);
    int side = dice(2) ? 1 : -1;

    if (level_way == upright_way)
        return false;
    add_hole(level, column * 8 + 4 + (upright_way ? side * inset : 0),
             row * 8 + 4 + (level_way ? side * inset : 0));
    return true;
}

static bool on_way(int cell, int *index)
{
    for (int i = 0; i <= way_length; i++)
        if ((int)way[i].y * TRAY_COLUMNS + (int)way[i].x == cell) {
            *index = i;
            return true;
        }
    return false;
}

static void add_holes(struct tray_level *level, const struct recipe *recipe)
{
    int beside = 0, ends = 0, index = 0;

    for (int tries = 0; tries < 400; tries++) {
        int cell = dice(CELLS);
        bool taken = cell == level->start || cell == level->goal;

        for (int i = 0; i < level->hole_count; i++)
            taken |= level->holes[i][1] / 8 * TRAY_COLUMNS +
                     level->holes[i][0] / 8 == cell;
        if (taken)
            continue;
        if (on_way(cell, &index)) {
            if (beside < recipe->way_holes && index > 10)
                beside += add_hole_beside(level, cell, recipe->inset);
        } else if (openings(level, cell) == 1 && ends < recipe->end_holes) {
            add_hole(level, cell % TRAY_COLUMNS * 8 + 4,
                     cell / TRAY_COLUMNS * 8 + 4);
            ends++;
        }
    }
}

static struct tray_level make_tray(const struct recipe *recipe)
{
    struct tray_level level;

    memset(&level, 0, sizeof(level));
    memset(level.right, 0xff, sizeof(level.right));
    memset(level.below, 0xff, sizeof(level.below));
    memset(visited, 0, sizeof(visited));
    carve(&level, dice(CELLS));
    for (int i = 0; i < recipe->loops; i++) {
        int cell = dice(CELLS), direction = dice(2);

        if (neighbour(cell, direction) >= 0)
            open_wall(&level, cell, direction);
    }
    level.start = dice(TRAY_COLUMNS);
    level.goal = CELLS - 1 - dice(2 * TRAY_COLUMNS);
    return level;
}

static struct tray_level make_level(const struct recipe *recipe)
{
    for (;;) {
        struct tray_level level = make_tray(recipe);
        int steps;

        if (!find_way(&level) || way_length < recipe->min_way * 8 ||
            way_length > recipe->max_way * 8)
            continue;
        add_holes(&level, recipe);
        if (level.hole_count < recipe->way_holes + recipe->end_holes)
            continue;
        steps = solve(&level);
        /* the holes must not have sent the way elsewhere */
        if (steps < 0 || way_length < recipe->min_way * 8)
            continue;
        level.par = steps;
        return level;
    }
}

static int difficulty(const struct tray_level *level)
{
    return level->par + level->hole_count * 60;
}

static int compare(const void *a, const void *b)
{
    return difficulty(a) - difficulty(b);
}

static void print_bytes(const uint8_t *bytes, int count)
{
    printf("{ ");
    for (int i = 0; i < count; i++)
        printf("%s0x%02x", i ? ", " : "", bytes[i]);
    printf(" }");
}

static void print_level(const struct tray_level *level)
{
    printf("    {\n        .right = ");
    print_bytes(level->right, TRAY_ROWS);
    printf(",\n        .below = ");
    print_bytes(level->below, TRAY_ROWS);
    printf(",\n        .start = %d, .goal = %d, .par = %d, .hole_count = %d,",
           level->start, level->goal, level->par, level->hole_count);
    for (int i = 0; i < level->hole_count; i++)
        printf("%s{ %d, %d },", i == 0 ? "\n        .holes = { "
                              : i % 6 == 0 ? "\n                   " : " ",
               level->holes[i][0], level->holes[i][1]);
    printf("%s    },\n", level->hole_count ? " },\n" : "\n");
}

const struct tray_level tray_levels[1];
const int tray_level_count;

int main(void)
{
    static const struct { int count; struct recipe recipe; } recipes[] = {
        { 2, { 40, 7, 14, 0, 0, 2 } },  { 3, { 26, 9, 16, 1, 1, 2 } },
        { 5, { 18, 12, 20, 2, 2, 2 } }, { 6, { 12, 14, 26, 3, 3, 1 } },
        { 6, { 9, 18, 32, 4, 3, 1 } },  { 6, { 6, 24, 40, 5, 3, 1 } },
        { 4, { 3, 30, 56, 6, 4, 1 } },
    };
    static struct tray_level levels[LEVELS];
    int count = 0;

    for (int r = 0; r < COUNT(recipes); r++)
        for (int i = 0; i < recipes[r].count; i++)
            levels[count++] = make_level(&recipes[r].recipe);
    qsort(levels, count, sizeof(levels[0]), compare);

    printf("/* SPDX-License-Identifier: GPL-2.0-or-later */\n"
           "/* Made by tests/make_levels.c, which has solved every one: change "
           "that, not\n * this. */\n#include \"board.h\"\n\n"
           "const struct tray_level tray_levels[] = {\n");
    for (int i = 0; i < count; i++)
        print_level(&levels[i]);
    printf("};\n\nconst int tray_level_count =\n"
           "    sizeof(tray_levels) / sizeof(tray_levels[0]);\n");
    return 0;
}
#endif
