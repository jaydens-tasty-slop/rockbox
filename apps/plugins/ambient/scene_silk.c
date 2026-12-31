/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Silk: a cloth in a slow wind, its folds bright where they face the light.
 * The canvas holds how a place is turned to the light. */
#include "scene.h"

#define PUSHES     3
#define PUSH_TIME  (4 * HZ)
#define PUSH_SIZE  (CANVAS_W * 45 / 100)

struct push { int x, y, time_left; };   /* dots, ticks */

struct silk { struct push pushes[PUSHES]; int next_push; int time; };
SCENE_STATE(silk);

static const struct palette_stop looks[][5] = {
    { { 0, 0x2A0618 }, { 90, 0x7A1434 }, { 170, 0xC83C54 },
      { 225, 0xF48C8C }, { 255, 0xFFDCD0 } },
    { { 0, 0x021428 }, { 90, 0x06426A }, { 170, 0x1484A8 },
      { 225, 0x68C8D8 }, { 255, 0xDCF8F4 } },
    { { 0, 0x180C06 }, { 90, 0x5A3014 }, { 170, 0xB4702C },
      { 225, 0xECB468 }, { 255, 0xFFF0CC } },
};

/* How far the cloth is pushed in at a dot */
static int push_at(int x, int y)
{
    int depth = 0;

    for (int i = 0; i < PUSHES; i++) {
        const struct push *push = &silk->pushes[i];
        int dx = x - push->x, dy = y - push->y;
        int inside = PUSH_SIZE * PUSH_SIZE - dx * dx - dy * dy;
        if (push->time_left > 0 && inside > 0)
            depth += inside * 256 / (PUSH_SIZE * PUSH_SIZE) *
                     push->time_left / PUSH_TIME;
    }
    return depth;
}

static void fold_row(int y)
{
    int time = silk->time;
    int down = y * 256 / CANVAS_W;

    for (int x = 0; x < CANVAS_W; x++) {
        int across = x * 256 / CANVAS_W;
        /* the wind bends the folds, and folds them again */
        int bend = noise(across * 7 / 4 + time / 2, down * 3 / 2 - time / 3);
        int twist = noise(across + bend * 2 + 4000, down * 2 + time);
        int turn = across * 2 + down * 3 + bend * 5 + twist * 3 +
                   push_at(x, y) * 2 + time * 2;
        int fold = sine(turn), small_fold = sine(turn * 2 + bend * 4);

        canvas.level[y][x] = ui_clamp(
            118 + fold * (96 + loudness() / 8) / 1024 + small_fold * 34 / 1024,
            0, 255);
    }
}

static void tick(int elapsed)
{
    silk->time += elapsed;
    for (int i = 0; i < PUSHES; i++)
        silk->pushes[i].time_left -= elapsed;
    for (int y = 0; y < CANVAS_H; y++)
        fold_row(y);
    scene_changed_all();
}

static void enter(int look)
{
    memset(silk, 0, sizeof(*silk));
    silk->time = random_below(50000);
    canvas_set_palette(looks[look]);
    tick(0);
}

static void touch(int x, int y)
{
    silk->pushes[silk->next_push] = (struct push){
        x / CANVAS_SCALE, y / CANVAS_SCALE, PUSH_TIME
    };
    silk->next_push = (silk->next_push + 1) % PUSHES;
}

const struct scene silk_scene = {
    .name = AMBIENT_SILK,
    .action = AMBIENT_PUSH,
    .looks = { AMBIENT_ROSE, AMBIENT_OCEAN, AMBIENT_COPPER },
    .swatch = { 0x7A1434, 0xF48C8C }, .frames_per_second = 10,
    .enter = enter, .tick = tick, .draw = canvas_draw_levels, .touch = touch,
};
