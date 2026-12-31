/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Plays Dew Point on the PC with a player who steers for the next foothold,
 * with a hand no quicker than a person's, and says how far it gets. The
 * world must never leave the drop without a foothold in reach. */
#include <stdio.h>
#include <stdlib.h>
#include "../dewpoint/climb.h"
#include "lib/tilt/angle.h"

#define GAMES       400
#define VIEW_HEIGHT (160 * UNIT)
#define BOUNCE_RISE (45 * UNIT)
#define MAX_STEPS   (50 * 60 * 20)

#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            printf("line %d: %s\n", __LINE__, #condition); \
            exit(1); \
        } \
    } while (0)

/* Each foothold is within a bounce of the one below it */
static void check_gaps(const struct climb *climb)
{
    int previous = climb->next_foothold;

    for (int i = 1; i < MAX_FOOTHOLDS; i++) {
        int next = (climb->next_foothold + i) % MAX_FOOTHOLDS;
        const struct foothold *low = &climb->footholds[previous];
        const struct foothold *high = &climb->footholds[next];

        if (low->half_width && high->half_width && !low->fall_speed &&
            !high->fall_speed)
            CHECK(high->y - low->y < BOUNCE_RISE);
        previous = next;
    }
}

/* The steps until the drop comes down to y, -1 if it never gets there */
static int steps_until(const struct climb *climb, int y)
{
    int height = climb->y, speed = climb->speed_y;

    for (int steps = 0; steps < 200; steps++) {
        speed -= 42;
        height += speed;
        if (speed < 0 && height <= y)
            return height - speed < y ? -1 : steps;
    }
    return -1;
}

/* The highest foothold that the drop can come down on */
static const struct foothold *aim(const struct climb *climb)
{
    const struct foothold *best = NULL;

    for (int i = 0; i < MAX_FOOTHOLDS; i++) {
        const struct foothold *foothold = &climb->footholds[i];
        int steps;

        if (!foothold->half_width || foothold->fall_speed ||
            foothold->y < climb->camera || (best && foothold->y < best->y))
            continue;
        steps = steps_until(climb, foothold->y);
        if (steps >= 0 && abs(way_round(climb->x, foothold->x)) <
                          foothold->half_width + (steps - 6) * 400)
            best = foothold;
    }
    return best;
}

static int play(unsigned seed)
{
    static struct climb climb;
    const struct foothold *target = NULL;
    int steering = 0, steps = 0;

    climb_begin(&climb, VIEW_HEIGHT, seed);
    for (; steps < MAX_STEPS; steps++) {
        int wanted;

        /* it makes up its mind at each bounce, and again if it missed */
        if (climb.happened != QUIET || !target ||
            steps_until(&climb, target->y) < 0)
            target = aim(&climb);
        wanted = target ? way_round(climb.x + 10 * climb.speed_x,
                                        target->x) / 4 : 0;

        steering = approach(steering, ui_clamp(wanted, -1000, 1000), 90);
        if (steps % 25 == 0)
            check_gaps(&climb);
        if (!climb_step(&climb, steering))
            break;
    }
    CHECK(climb.x >= 0 && climb.x < WORLD_WIDTH);
    return climb.highest / (METRE / 100);
}

static int compare(const void *a, const void *b)
{
    return *(const int *)a - *(const int *)b;
}

int main(void)
{
    static int heights[GAMES];

    for (int i = 0; i < GAMES; i++)
        heights[i] = play(i * 7919 + 1);
    qsort(heights, GAMES, sizeof(heights[0]), compare);
    printf("%d games; centimetres: lowest %d, a quarter %d, half %d, "
           "three quarters %d, best %d\n", GAMES, heights[0],
           heights[GAMES / 4], heights[GAMES / 2], heights[GAMES * 3 / 4],
           heights[GAMES - 1]);
    return 0;
}
