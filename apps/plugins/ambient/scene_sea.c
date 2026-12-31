/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The sea at rest, with the moon or a low sun over it and its light on the
 * water. */
#include "scene.h"

#define GLINTS      (UI_SMALL ? 60 : 100)
#define RIPPLE_TIME (4 * HZ)
#define HORIZON     (LCD_HEIGHT * 42 / 100)
#define FIRST_ROW   (HORIZON / CANVAS_SCALE)
#define WATER_ROWS  (CANVAS_H - FIRST_ROW)

/* A short bright line where a wave turns the light to the eye */
struct glint { int16_t across; uint8_t depth, phase, pace; };

struct sea {
    struct glint glints[GLINTS];
    int look, time;
    int ripple_x, ripple_depth, ripple_age;     /* dots, ticks */
};
SCENE_STATE(sea);

static const struct {
    ui_color sky[4], water[3];
    ui_color light, glow;
    int8_t light_height;                /* over the horizon, percent of it */
    int8_t light_radius;
    uint8_t haze;                       /* how far its light spreads, of 256 */
} looks[] = {
    { { 0x030814, 0x081730, 0x16304E, 0x2C4C68 },
      { 0x1C3A54, 0x0B2038, 0x040C1A }, 0xF4F0DC, 0x7890B0, 62, 15, 110 },
    { { 0x2A2050, 0x7A3A64, 0xD8684C, 0xFFB860 },
      { 0xC86C50, 0x5C3458, 0x1C1638 }, 0xFFE8A0, 0xFFA040, 14, 22, 100 },
    { { 0x4C88B8, 0x84B4D0, 0xC4D8DC, 0xF4E4D0 },
      { 0x9CC4CC, 0x3C8C9C, 0x12505F }, 0xFFFFF0, 0xFFE8B8, 36, 17, 26 },
};

static int light_y(void)
{
    return HORIZON - HORIZON * looks[sea->look].light_height / 100;
}

/* ---- the water ---- */

static int ripple_height(int x, int depth)
{
    /* a circle on the water, seen from low above it */
    int dx = abs(x - sea->ripple_x), dy = abs(depth - sea->ripple_depth) * 3;
    int distance = MAX(dx, dy) + MIN(dx, dy) * 3 / 8;
    int front = sea->ripple_age * CANVAS_W * 7 / 10 / RIPPLE_TIME;
    int left = RIPPLE_TIME - sea->ripple_age;
    int from_front = (distance - front) * 240 / CANVAS_W;

    if (left <= 0 || from_front > 12 || from_front < -36)
        return 0;
    return sine(from_front * 60) * left / RIPPLE_TIME / 18;
}

/* Waves are small and close at the horizon, long near the shore */
static void paint_water_row(int depth, struct paint *row)
{
    const struct paint light = paint_of(looks[sea->look].light);
    int near = depth * 256 / WATER_ROWS;
    int distance = 256 * 40 / (near + 20);
    int swell_y = distance * 26 + sea->time * 2;
    int lit_width = CANVAS_W * (30 + near / 3) / 256;

    for (int x = 0; x < CANVAS_W; x++) {
        int from_middle = x - CANVAS_W / 2;
        int across = from_middle * 60 / CANVAS_W * (distance + 40) / 7;
        int swell = noise(across + 20000 + sea->time / 2, swell_y) +
                    noise(across * 2 + 9000 - sea->time, swell_y * 2) / 2;
        int height = swell - 190 + ripple_height(x, depth) * 2;
        int in_light = 256 - abs(from_middle) * 256 / lit_width;
        int strength = height * (24 + near / 5) / 256;

        if (in_light > 0)
            strength += in_light * MAX(height + 90, 0) / (420 + near);
        paint_add(&row[x], light, strength);
    }
}

static void paint_water(void)
{
    canvas_gradient(FIRST_ROW * CANVAS_SCALE, LCD_HEIGHT,
                    looks[sea->look].water, 3);
    for (int depth = 0; depth < WATER_ROWS; depth++)
        paint_water_row(depth, canvas.paint[FIRST_ROW + depth]);
}

/* ---- the scene ---- */

static void tick(int elapsed)
{
    sea->time += elapsed + loudness() * elapsed / 128;
    sea->ripple_age += elapsed;
    paint_water();
    scene_changed((struct rect){ 0, HORIZON - CANVAS_SCALE, LCD_WIDTH,
                                 LCD_HEIGHT });
}

static void tell_colors(int look)
{
    const ui_color *sky = looks[look].sky, *water = looks[look].water;
    ui_color light = looks[look].light, glow = looks[look].glow;
    const ui_color colors[] = {
        sky[0], sky[1], sky[2], sky[3], water[0], water[1], water[2], light,
        glow, ui_mix(water[1], light, 50), ui_mix(sky[2], glow, 40),
        ui_mix(water[0], light, 25),
    };

    few_colors_choose(colors, ARRAYLEN(colors));
}

static void enter(int look)
{
    tell_colors(look);
    memset(sea, 0, sizeof(*sea));
    sea->look = look;
    sea->time = random_below(10000);
    sea->ripple_age = RIPPLE_TIME;
    for (int i = 0; i < GLINTS; i++)
        sea->glints[i] = (struct glint){
            /* most of them near the middle */
            .across = random_between(-128, 128) * random_below(256) / 256,
            .depth = random_below(256),
            .phase = random_below(256),
            .pace = random_between(3, 9),
        };
    canvas_gradient(0, HORIZON + CANVAS_SCALE, looks[look].sky, 4);
    canvas_glow(LCD_WIDTH / 2, light_y(), LCD_WIDTH * 6 / 10,
                looks[look].glow, looks[look].haze);
    canvas_glow(LCD_WIDTH / 2, light_y(), SIZED(52), looks[look].light,
                looks[look].haze * 3 / 4);
    paint_water();
}

static void draw_glint(const struct glint *glint)
{
    int near = glint->depth * glint->depth / 256;
    int light = sine(glint->phase * 4 + sea->time * glint->pace / 2);
    int half_width = SIZED_SUB(2 + near / 40);
    int x = UI_SUBPIXELS(LCD_WIDTH / 2) +
            glint->across * LCD_WIDTH * (50 + near / 2) / 4096;
    int y = UI_SUBPIXELS(HORIZON + 2) + near * (LCD_HEIGHT - HORIZON) / 16;

    if (light <= 0)
        return;
    ui_line_sub(x - half_width, y, x + half_width, y,
                12 + near * SIZED_SUB(1) / 200, looks[sea->look].light,
                light * light / 5200);
}

static void draw(void)
{
    struct rect sky = { 0, 0, LCD_WIDTH, HORIZON }, before;

    canvas_draw();
    before = ui_clip(sky);              /* a low sun is behind the sea */
    ui_circle(LCD_WIDTH / 2, light_y(),
              SIZED(looks[sea->look].light_radius), looks[sea->look].light);
    ui_clip_restore(before);
    for (int i = 0; i < GLINTS; i++)
        draw_glint(&sea->glints[i]);
}

static void touch(int x, int y)
{
    sea->ripple_x = x / CANVAS_SCALE;
    sea->ripple_depth = MAX(y / CANVAS_SCALE - FIRST_ROW, 2);
    sea->ripple_age = 0;
}

const struct scene sea_scene = {
    .name = AMBIENT_SEA,
    .action = AMBIENT_RIPPLE,
    .looks = { AMBIENT_MOONLIGHT, AMBIENT_SUNSET, AMBIENT_MORNING },
    .swatch = { 0x16304E, 0xF4F0DC }, .frames_per_second = 10,
    .enter = enter, .tick = tick, .draw = draw, .touch = touch,
};
