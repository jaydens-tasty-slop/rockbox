/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The aurora: three curtains of light that hang in the sky and sway. */
#include "scene.h"
#include "landscape.h"

#define CURTAINS     3
#define STARS        40
#define FADE_STEPS   256
#define WAVE_TIME    (4 * HZ)           /* what a touch sends along them */

struct curtain_column { int16_t bottom; uint8_t light; };  /* 1/16 dots */

struct aurora {
    struct curtain_column columns[CURTAINS][CANVAS_W];
    uint8_t fade[FADE_STEPS];           /* the light from bottom to top */
    struct { int16_t x, y; } stars[STARS];
    int look, time;
    int wave_x, wave_age;               /* dots, ticks */
};
SCENE_STATE(aurora);

static const struct { ui_color sky[3], low, high; } looks[] = {
    { { 0x02050F, 0x041426, 0x0A2A38 }, 0x30F088, 0x6040D0 },
    { { 0x07040F, 0x160C2A, 0x2A1838 }, 0xFF5890, 0x5038D8 },
    { { 0x02040F, 0x060F2E, 0x0C2448 }, 0x30B8FF, 0x8848E8 },
};

static struct hills far_hills(void)
{
    return (struct hills){
        .base = LCD_HEIGHT * 87 / 100, .rise = LCD_HEIGHT / 18, .phase = 80,
        .color = ui_mix(looks[aurora->look].sky[2], 0x000000, 45),
    };
}

static struct hills near_hills(void)
{
    return (struct hills){
        .base = LCD_HEIGHT * 94 / 100, .rise = LCD_HEIGHT / 30, .phase = 620,
        .color = 0x02060A, .trees = 9, .tree_color = 0x02060A,
    };
}

static int sky_rows(void)
{
    return LCD_HEIGHT * 88 / 100 / CANVAS_SCALE;
}

/* ---- the curtains ---- */

static int wave_light(int x)
{
    int front = aurora->wave_age * CANVAS_W / (WAVE_TIME / 2);
    int from_front = abs(abs(x - aurora->wave_x) - front) * 240 / CANVAS_W;
    int left = WAVE_TIME - aurora->wave_age;

    if (left <= 0)
        return 0;
    return MAX(48 - from_front, 0) * 4 * left / WAVE_TIME;
}

/* Where each column of a curtain ends below, and how bright it is */
static void hang_curtain(int curtain)
{
    int time = aurora->time, folds = 350 + 90 * curtain;
    int middle = CANVAS_H * (45 + 14 * curtain) / 100;

    for (int x = 0; x < CANVAS_W; x++) {
        int place = x * folds / CANVAS_W + curtain * 300;
        int sway = sine(place + time / (3 + curtain)) +
                   sine(2 * place - time / 5) / 2;
        int rays = noise(x * 2600 / CANVAS_W + sway / 4 + curtain * 5000,
                         time * (2 + curtain) / 3);
        int patches = noise(x * 500 / CANVAS_W - time / 3 + curtain * 3000,
                            time / 4 + curtain * 512);
        int light = patches * (110 + rays) / 340 + loudness() / 5 +
                    wave_light(x);
        aurora->columns[curtain][x] = (struct curtain_column){
            .bottom = middle * 16 + sway * CANVAS_H / 13 * 16 / SINE_ONE,
            .light = MIN(light, 255),
        };
    }
}

/* The light a curtain adds to a dot: sharp below, fading upwards */
static int light_at(const struct curtain_column *column, int y)
{
    int above = (column->bottom - y * 16) * FADE_STEPS / (CANVAS_H * 8);

    if (above < 0 || above >= FADE_STEPS)
        return 0;
    return aurora->fade[above] * column->light >> 8;
}

static void light_row(int y, const struct paint tints[CURTAINS])
{
    for (int curtain = 0; curtain < CURTAINS; curtain++)
        for (int x = 0; x < CANVAS_W; x++) {
            int light = light_at(&aurora->columns[curtain][x], y);
            if (light)
                paint_add(&canvas.paint[y][x], tints[curtain], light);
        }
}

static void paint_sky(void)
{
    ui_color low = looks[aurora->look].low, high = looks[aurora->look].high;

    canvas_gradient(0, LCD_HEIGHT, looks[aurora->look].sky, 3);
    for (int i = 0; i < CURTAINS; i++)
        hang_curtain(i);
    for (int y = 0; y < sky_rows(); y++) {
        struct paint tints[CURTAINS];
        for (int i = 0; i < CURTAINS; i++) {
            /* the colour turns with the height over the curtain's end */
            int above = CANVAS_H * (50 + 14 * i) / 100 - y;
            tints[i] = paint_of(ui_mix(low, high,
                                       above * 260 / CANVAS_H));
        }
        light_row(y, tints);
    }
}

/* ---- the scene ---- */

static void tick(int elapsed)
{
    aurora->time += elapsed;
    aurora->wave_age += elapsed;
    paint_sky();
    scene_changed((struct rect){ 0, 0, LCD_WIDTH,
                                 sky_rows() * CANVAS_SCALE });
}

static void tell_colors(int look)
{
    const ui_color *sky = looks[look].sky;
    ui_color low = looks[look].low, high = looks[look].high;
    const ui_color colors[] = {
        sky[0], sky[1], sky[2], low, ui_mix(sky[1], low, 50),
        ui_mix(sky[1], high, 50), ui_mix(sky[2], low, 25),
        ui_mix(sky[1], high, 25), ui_mix(sky[2], low, 75),
        near_hills().color, 0xFFFFFF, high,
    };

    few_colors_choose(colors, ARRAYLEN(colors));
}

static void enter(int look)
{
    tell_colors(look);
    memset(aurora, 0, sizeof(*aurora));
    aurora->look = look;
    aurora->time = random_below(100000);
    aurora->wave_age = WAVE_TIME;
    for (int i = 0; i < FADE_STEPS; i++) {
        int left = FADE_STEPS - i;
        aurora->fade[i] = MIN(i * 14, 255) * left / FADE_STEPS * left /
                          FADE_STEPS;
    }
    for (int i = 0; i < STARS; i++) {
        aurora->stars[i].x = random_below(UI_SUBPIXELS(LCD_WIDTH));
        aurora->stars[i].y = random_below(UI_SUBPIXELS(LCD_HEIGHT * 8 / 10));
    }
    paint_sky();
}

static void draw(void)
{
    struct hills far = far_hills(), near = near_hills();

    canvas_draw();
    for (int i = 0; i < STARS; i++)
        ui_circle_sub(aurora->stars[i].x, aurora->stars[i].y, 8 + i % 5,
                      0xE8F0FF, 60 + i * 4);
    hills_draw(&far);
    hills_draw(&near);
}

static void touch(int x, int y)
{
    (void)y;
    aurora->wave_x = x / CANVAS_SCALE;
    aurora->wave_age = 0;
}

const struct scene aurora_scene = {
    .name = AMBIENT_AURORA,
    .action = AMBIENT_WAVE,
    .looks = { AMBIENT_GREEN, AMBIENT_ROSE, AMBIENT_BLUE },
    .swatch = { 0x0A3040, 0x30F088 }, .frames_per_second = 10,
    .enter = enter, .tick = tick, .draw = draw, .touch = touch,
};
