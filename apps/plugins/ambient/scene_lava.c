/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A lava lamp: wax that warms up at the bottom, rises, cools and sinks. The
 * canvas holds how much wax is near; where that passes a level the palette
 * turns from the liquid to the wax. */
#include "scene.h"

#define BLOBS      8
#define WARMTH_TOP 256
#define LIQUID     80                   /* the levels below are liquid */

/* 1/256 dots, and 1/256 dots a second */
struct blob { int x, y, speed_x, speed_y, warmth, radius; };

struct lava { struct blob blobs[BLOBS]; int time; };
SCENE_STATE(lava);

static const struct palette_stop looks[][6] = {
    { { 0, 0x1C0620 }, { LIQUID, 0x5A0F3C }, { 104, 0x7C1A34 },
      { 124, 0xF0521C }, { 190, 0xFF8A2C }, { 255, 0xFFD070 } },
    { { 0, 0x04122C }, { LIQUID, 0x0A3A5C }, { 104, 0x105464 },
      { 124, 0x1CB8A0 }, { 190, 0x50E0B0 }, { 255, 0xD4FFD8 } },
    { { 0, 0x120830 }, { LIQUID, 0x34187A }, { 104, 0x582086 },
      { 124, 0xE040A0 }, { 190, 0xFF78B4 }, { 255, 0xFFD0DC } },
};

/* ---- the wax ---- */

static void move_blob(struct blob *blob, int index, int elapsed)
{
    int bottom = CANVAS_H * 256, height = blob->y * 256 / bottom;
    /* 0..256 from top to bottom is also how warm it gets there */
    int warming = (height - blob->warmth) * elapsed / (12 * HZ / 10);
    int lift = (blob->warmth - 128) * CANVAS_H / 9;
    int sideways = (noise(lava->time * 2 / 3, index * 256) - 128) *
                   CANVAS_W / 14;

    blob->warmth = ui_clamp(blob->warmth + warming / 4 +
                            (loudness() * elapsed / HZ) / 8, 0, WARMTH_TOP);
    blob->speed_y += (-lift - blob->speed_y) * elapsed / (2 * HZ);
    blob->speed_x += (sideways - blob->speed_x) * elapsed / HZ;
    blob->x += blob->speed_x * elapsed / HZ;
    blob->y += blob->speed_y * elapsed / HZ;
    blob->x = ui_clamp(blob->x, 0, CANVAS_W * 256);
    blob->y = ui_clamp(blob->y, -blob->radius / 2, bottom + blob->radius / 2);
}

/* More in the middle, nothing from the radius outwards */
static void add_blob(const struct blob *blob)
{
    int radius = blob->radius >> 8;
    int column = blob->x >> 8, row = blob->y >> 8;
    int scale = 65536 / (radius * radius);

    for (int y = MAX(row - radius, 0); y <= MIN(row + radius, CANVAS_H - 1);
         y++)
        for (int x = MAX(column - radius, 0);
             x <= MIN(column + radius, CANVAS_W - 1); x++) {
            /* 1/16 dots: they move by less than a dot at a time */
            int dx = x * 16 - (blob->x >> 4), dy = y * 16 - (blob->y >> 4);
            int inside = 256 - ((dx * dx + dy * dy) * scale >> 16);
            if (inside > 0)
                canvas.level[y][x] = MIN(canvas.level[y][x] +
                                         (inside * inside * 5 >> 11), 255);
        }
}

/* The liquid is lit from below, and wax lies at the bottom */
static void fill_with_liquid(void)
{
    int pool = CANVAS_H / 9;

    for (int y = 0; y < CANVAS_H; y++) {
        int level = y * 60 / CANVAS_H;
        int in_pool = y - (CANVAS_H - pool);
        if (in_pool > 0)
            level += in_pool * 100 / pool;
        memset(canvas.level[y], level, CANVAS_W);
    }
}

static void draw_wax(void)
{
    fill_with_liquid();
    for (int i = 0; i < BLOBS; i++)
        add_blob(&lava->blobs[i]);
}

/* ---- the scene ---- */

static void tick(int elapsed)
{
    lava->time += elapsed;
    for (int i = 0; i < BLOBS; i++)
        move_blob(&lava->blobs[i], i, elapsed);
    draw_wax();
    scene_changed_all();
}

static void enter(int look)
{
    memset(lava, 0, sizeof(*lava));
    canvas_set_palette(looks[look]);
    for (int i = 0; i < BLOBS; i++)
        lava->blobs[i] = (struct blob){
            .x = random_below(CANVAS_W * 256),
            .y = CANVAS_H * 256 * i / (BLOBS - 1),
            .warmth = random_below(WARMTH_TOP),
            .radius = CANVAS_W * random_between(44, 76),
        };
    draw_wax();
}

/* A finger warms what is near it, and pushes it away */
static void touch(int x, int y)
{
    x = x * 256 / CANVAS_SCALE;
    y = y * 256 / CANVAS_SCALE;
    for (int i = 0; i < BLOBS; i++) {
        struct blob *blob = &lava->blobs[i];
        if (abs(blob->x - x) > blob->radius || abs(blob->y - y) > blob->radius)
            continue;
        blob->warmth = WARMTH_TOP;
        blob->speed_x += (blob->x - x) / 2;
        blob->speed_y += (blob->y - y) / 2;
    }
}

const struct scene lava_scene = {
    .name = AMBIENT_LAVA_LAMP,
    .action = AMBIENT_WARM,
    .looks = { AMBIENT_SUNSET, AMBIENT_LAGOON, AMBIENT_ORCHID },
    .swatch = { 0x5A0F3C, 0xFF7424 }, .frames_per_second = 12,
    .enter = enter, .tick = tick, .draw = canvas_draw_levels, .touch = touch,
};
