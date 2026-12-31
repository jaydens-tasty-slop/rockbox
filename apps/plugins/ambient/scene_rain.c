/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Rain on a window, with lights out of focus behind it. Drops gather, and
 * the heavy ones run down and take others with them. Only what moves is
 * drawn again. */
#include "scene.h"

#define DROPS        (UI_SMALL ? 60 : 110)
#define MAX_RUNNING  3                  /* each is a part of the screen */
#define SMALLEST     SIZED_SUB(UI_SMALL ? 2 : 1)
#define LARGEST      SIZED_SUB(UI_SMALL ? 11 : 9)

struct drop {
    int16_t x, y, radius;               /* 1/16 px; radius 0: none */
    int16_t speed;                      /* 1/16 px a second; 0: it stays */
    int16_t trail;                      /* until it leaves a small one */
};

struct rain { struct drop drops[DROPS]; int look; };
SCENE_STATE(rain);

struct view_outside {
    ui_color sky[3];
    ui_color lights[4];
    ui_color in_drop;                   /* what a drop gathers */
};
static const struct view_outside views_outside[] = {
    { { 0x0A1020, 0x141B33, 0x2A2038 },
      { 0xFFA640, 0xFF5A3C, 0x58B8E8, 0xFFE0A0 }, 0xD8C8B8 },
    { { 0x1A1434, 0x4A2A54, 0x8A4A50 },
      { 0xFFB070, 0xFF7C70, 0xB080E0, 0xFFD8A8 }, 0xF0C8C0 },
    { { 0x52707A, 0x44685A, 0x1E3C30 },
      { 0x86B868, 0xB8D080, 0x4C9080, 0xD8E0B0 }, 0xE4F0E8 },
};

/* ---- the drops ---- */

static struct rect drop_area(const struct drop *drop)
{
    int x = drop->x / 16, y = drop->y / 16, radius = drop->radius / 16 + 2;

    return (struct rect){ x - radius, y - 2 * radius, 2 * radius + 1,
                          3 * radius + 1 };
}

static void take_away(struct drop *drop)
{
    scene_changed(drop_area(drop));
    drop->radius = drop->speed = 0;
}

/* An unused one, or else the smallest gives way */
static struct drop *free_drop(void)
{
    struct drop *smallest = &rain->drops[0];

    for (int i = 1; i < DROPS; i++)
        if (rain->drops[i].radius < smallest->radius)
            smallest = &rain->drops[i];
    if (smallest->radius)
        take_away(smallest);
    return smallest;
}

static struct drop *add_drop(int x, int y, int radius)
{
    struct drop *drop = free_drop();

    *drop = (struct drop){ .x = x, .y = y, .radius = radius };
    scene_changed(drop_area(drop));
    return drop;
}

static void add_random_drop(void)
{
    int size = random_below(256);

    add_drop(random_below(UI_SUBPIXELS(LCD_WIDTH)),
             random_below(UI_SUBPIXELS(LCD_HEIGHT)),
             SMALLEST + (LARGEST - SMALLEST) * size / 256 * size / 256);
}

static int running_count(void)
{
    int count = 0;

    for (int i = 0; i < DROPS; i++)
        count += rain->drops[i].speed > 0;
    return count;
}

/* The heaviest one can hold no longer */
static void let_one_run(void)
{
    struct drop *heaviest = &rain->drops[0];

    for (int i = 1; i < DROPS; i++)
        if (!rain->drops[i].speed && rain->drops[i].radius > heaviest->radius)
            heaviest = &rain->drops[i];
    if (heaviest->radius > LARGEST / 2 && running_count() < MAX_RUNNING)
        heaviest->speed = SIZED_SUB(20);
}

/* ---- running down ---- */

/* It takes those it touches */
static void gather(struct drop *runner)
{
    for (int i = 0; i < DROPS; i++) {
        struct drop *other = &rain->drops[i];
        int reach = runner->radius + other->radius;
        if (other == runner || !other->radius || other->y < runner->y ||
            abs(other->x - runner->x) > reach ||
            other->y - runner->y > reach)
            continue;
        runner->radius = MIN(runner->radius + other->radius / 6, LARGEST);
        runner->x += (other->x - runner->x) / 4;
        take_away(other);
    }
}

/* In fits and starts, and to and fro a little */
static void run_down(struct drop *drop, int elapsed)
{
    int pace = noise(drop->y / 3, drop->x), step;

    scene_changed(drop_area(drop));
    drop->speed = SIZED_SUB(12) + SIZED_SUB(150) * MAX(pace - 90, 0) / 165;
    step = drop->speed * elapsed / HZ;
    drop->y += step;
    drop->x += (noise(drop->y / 4, drop->radius * 8) - 128) * step / 700;
    drop->trail -= step;
    if (drop->trail <= 0) {
        add_drop(drop->x, drop->y - 2 * drop->radius,
                 random_between(SMALLEST, SMALLEST * 2));
        drop->trail = random_between(SIZED_SUB(8), SIZED_SUB(22));
        drop->radius -= SIZED_SUB(1) / 6;
    }
    gather(drop);
    scene_changed(drop_area(drop));
    if (drop->y > UI_SUBPIXELS(LCD_HEIGHT + 20))
        take_away(drop);
    else if (drop->radius < SMALLEST * 2)
        drop->speed = 0;                /* it has left itself behind */
}

static void tick(int elapsed)
{
    for (int i = 0; i < DROPS; i++)
        if (rain->drops[i].speed > 0)
            run_down(&rain->drops[i], elapsed);
    if (happens_every(HZ / 4, elapsed))
        add_random_drop();
    if (happens_every(5 * HZ / 4, elapsed))
        let_one_run();
}

/* ---- */

static void paint_outside(const struct view_outside *view)
{
    canvas_gradient(0, LCD_HEIGHT, view->sky, ARRAYLEN(view->sky));
    for (int i = 0; i < 20; i++) {
        /* far ones are small and gather at the height of the eye */
        int radius = SIZED(random_between(14, 34));
        int x = i * 7 % 20 * LCD_WIDTH / 20 + random_below(LCD_WIDTH / 12);
        int y = LCD_HEIGHT * 58 / 100 +
                random_between(-12, 12) * radius * LCD_HEIGHT / LCD_WIDTH / 9;
        canvas_disc(x, y, radius, view->lights[i % ARRAYLEN(view->lights)],
                    random_between(40, 105));
    }
}

static void tell_colors(const struct view_outside *view)
{
    const ui_color colors[] = {
        view->sky[0], view->sky[1], view->sky[2], view->in_drop,
        view->lights[0], view->lights[1], view->lights[2],
        ui_mix(view->sky[1], view->lights[0], 40),
        ui_mix(view->sky[1], view->lights[1], 40),
        ui_mix(view->sky[1], view->lights[2], 40),
        ui_mix(view->sky[1], view->lights[3], 60), 0x080C14, 0xFFFFFF,
    };

    few_colors_choose(colors, ARRAYLEN(colors));
}

static void enter(int look)
{
    tell_colors(&views_outside[look]);
    memset(rain, 0, sizeof(*rain));
    rain->look = look;
    paint_outside(&views_outside[look]);
    for (int i = 0; i < DROPS * 3 / 4; i++)
        add_random_drop();
}

/* A drop shows what is behind it upside down: dark above, light below */
static void draw_drop(const struct drop *drop, ui_color light)
{
    int radius = drop->radius;

    if (drop->speed)                    /* drawn out by its weight */
        ui_circle_sub(drop->x, drop->y - radius * 3 / 4, radius * 2 / 3,
                      0x080C14, 90);
    ui_circle_sub(drop->x, drop->y, radius, 0x080C14, 120);
    ui_circle_sub(drop->x, drop->y + radius / 4, radius * 2 / 3, light, 90);
    ui_circle_sub(drop->x + radius / 8, drop->y + radius / 2, radius / 3,
                  light, 130);
    if (radius > SIZED_SUB(2))
        ui_circle_sub(drop->x - radius / 3, drop->y - radius / 3, radius / 5,
                      0xFFFFFF, 220);
}

static void draw(void)
{
    canvas_draw();
    for (int i = 0; i < DROPS; i++)
        if (rain->drops[i].radius && ui_visible(drop_area(&rain->drops[i])))
            draw_drop(&rain->drops[i], views_outside[rain->look].in_drop);
}

static void touch(int x, int y)
{
    static int last_x, last_y;
    struct drop *drop;

    /* a finger that moves leaves some, not one for each step */
    if (abs(x - last_x) + abs(y - last_y) < SIZED(24))
        return;
    last_x = x;
    last_y = y;
    drop = add_drop(UI_SUBPIXELS(x), UI_SUBPIXELS(y), LARGEST);
    if (running_count() < MAX_RUNNING)
        drop->speed = SIZED_SUB(20);
}

const struct scene rain_scene = {
    .name = AMBIENT_RAIN,
    .action = AMBIENT_DROP,
    .looks = { AMBIENT_CITY, AMBIENT_DUSK, AMBIENT_GARDEN },
    .swatch = { 0x24304E, 0xFFA640 }, .frames_per_second = 14,
    .enter = enter, .tick = tick, .draw = draw, .touch = touch,
};
