/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Turns and shakes Sand Picture on a PC. No grain may be lost or made, nothing may move while it lies flat, and the
 * sand comes to rest at the side that is down, though it stays in heaps, as
 * sand does. */
#include <stdio.h>
#include "../sandpicture/sand.h"
#include "lib/tilt/angle.h"

static struct sand sand;

/* Grains in the half that is down, in percent */
static int settled(int gravity_x, int gravity_y)
{
    int down = 0;

    for (int y = 0; y < SAND_ROWS; y++)
        for (int x = 0; x < SAND_COLUMNS; x++) {
            uint8_t cell = sand.cells[y][x];
            int side = (2 * x - SAND_COLUMNS + 1) * gravity_x +
                       (2 * y - SAND_ROWS + 1) * gravity_y;

            down += cell != SAND_EMPTY && cell != SAND_SOLID && side > 0;
        }
    return down * 100 / sand_grains(&sand);
}

int main(void)
{
    int problems = 0;

    for (int scene = 0; scene < SCENE_COUNT; scene++) {
        int grains, worst_settled = 100, longest = 0;

        sand_begin(&sand, scene, 7);
        grains = sand_grains(&sand);
        for (int turn = 0; turn < 24; turn++) {
            int x = cosine(wrap_angle(turn * DEGREES(105)));
            int y = sine(wrap_angle(turn * DEGREES(105)));
            int steps = 0, still = 0;

            if (turn % 4 == 3)
                sand_shake(&sand);
            for (; steps < 1500 && still < 25; steps++) {
                sand_step(&sand, x, y);
                still = sand.moved < 12 ? still + 1 : 0;
            }
            longest = larger(longest, steps);
            if (scene == SCENE_FRAME)
                worst_settled = smaller(worst_settled, settled(x, y));
            sand_step(&sand, 20, -20);
            problems += sand.moved != 0;
        }
        printf("scene %d: %d grains, %d after; settled %d %% or more, in %d "
               "steps\n", scene, grains, sand_grains(&sand), worst_settled,
               longest);
        problems += sand_grains(&sand) != grains || worst_settled < 70;
    }
    printf("%d problems\n", problems);
    return problems != 0;
}
