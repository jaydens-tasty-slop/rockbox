/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A night sky that turns slowly round its pole, and now and then a shooting
 * star. */
#include "scene.h"
#include "landscape.h"

#define STARS       (UI_SMALL ? 110 : 190)
#define TURN_TIME   (25 * 60 * HZ)      /* once round */
#define SKY_EVERY   (HZ / 3)            /* it turns too slowly to need more */
#define METEOR_TIME (HZ * 8 / 10)
#define POLE_X      (LCD_WIDTH * 6 / 10)
#define POLE_Y      (LCD_HEIGHT * 38 / 100)

struct star { int16_t angle, distance; uint8_t light, tint; };

struct stars {
    struct star list[STARS];
    int look;
    int time, since_sky;                /* ticks */
    struct { int x, y, dx, dy, age; } meteor;   /* px; age in ticks */
};
SCENE_STATE(stars);

static const ui_color skies[][3] = {
    { 0x02040C, 0x07102A, 0x1C2C4E },
    { 0x06030F, 0x160C30, 0x4A2850 },
    { 0x01070A, 0x051E26, 0x1A4A48 },
};
static const ui_color ground[] = { 0x010308, 0x04020A, 0x010606 };
static const ui_color tints[] = { 0xFFFFFF, 0xC4D8FF, 0xFFE4BC, 0xFFFFFF };

static struct hills hills(void)
{
    return (struct hills){
        .base = LCD_HEIGHT * 91 / 100, .rise = LCD_HEIGHT / 24, .phase = 300,
        .color = ground[stars->look], .trees = 13,
        .tree_color = ground[stars->look],
    };
}

/* How far the sky has turned, in 1/64 of FULL_TURN's units */
static int turned(void)
{
    return (int64_t)stars->time * FULL_TURN * 64 / TURN_TIME;
}

/* ---- the sky ---- */

/* The sine of an angle in 1/64 units */
static int fine_sine(int angle)
{
    int low = sine(angle >> 6), high = sine((angle >> 6) + 1);

    return low * 16 + (high - low) * (angle & 63) / 4;  /* times 16 */
}

/* A band of faint light, thick and thin, that turns with the stars */
static void paint_milky_way(void)
{
    struct paint light = { 150, 165, 215 };
    int across = fine_sine(turned() + 100 * 64) / 64;
    int along = fine_sine(turned() + (100 + FULL_TURN / 4) * 64) / 64;
    int rows = hills_top(&(struct hills){ .base = LCD_HEIGHT * 95 / 100 }) /
               CANVAS_SCALE;

    for (int y = 0; y < rows; y++)
        for (int x = 0; x < CANVAS_W; x++) {
            int dx = x - POLE_X / CANVAS_SCALE, dy = y - POLE_Y / CANVAS_SCALE;
            int u = (dx * along + dy * across) * 60 / CANVAS_W;
            int v = (dy * along - dx * across) * 60 / CANVAS_W;
            int from_middle = abs(u - 3200) / 18;
            if (from_middle >= 256)
                continue;
            int cloud = noise(u / 5 + 9000, v / 9 + 9000) +
                        noise(u / 2 + 9000, v / 3 + 9000) / 2;
            int strength = (256 - from_middle) * (256 - from_middle) / 256;
            paint_add(&canvas.paint[y][x], light, strength * cloud / 900);
        }
}

static void paint_sky(void)
{
    canvas_gradient(0, LCD_HEIGHT, skies[stars->look], 3);
    paint_milky_way();
}

/* ---- time ---- */

static struct rect meteor_area(void)
{
    int x = stars->meteor.x, y = stars->meteor.y;
    int end_x = x + stars->meteor.dx, end_y = y + stars->meteor.dy;

    return (struct rect){ MIN(x, end_x) - 3, MIN(y, end_y) - 3,
                          abs(end_x - x) + 6, abs(end_y - y) + 6 };
}

static void send_meteor(int x, int y)
{
    int length = random_between(SIZED(60), SIZED(110));

    stars->meteor.x = x;
    stars->meteor.y = y;
    stars->meteor.dx = random_below(2) ? length : -length;
    stars->meteor.dy = length * random_between(30, 80) / 100;
    stars->meteor.age = 0;
}

static void tick(int elapsed)
{
    stars->time += elapsed;
    stars->since_sky += elapsed;
    if (stars->since_sky >= SKY_EVERY) {
        stars->since_sky = 0;
        paint_sky();
        scene_changed_all();
    }
    if (stars->meteor.age <= METEOR_TIME) {
        stars->meteor.age += elapsed;
        scene_changed(meteor_area());
    } else if (happens_every(25 * HZ, elapsed))
        send_meteor(random_below(LCD_WIDTH), random_below(LCD_HEIGHT / 3));
}

static void tell_colors(int look)
{
    const ui_color *sky = skies[look];
    const ui_color colors[] = {
        sky[0], sky[1], sky[2], ground[look], tints[0], tints[1], tints[2],
        ui_mix(sky[0], sky[1], 50), ui_mix(sky[1], sky[2], 50),
        ui_mix(sky[1], tints[1], 20), ui_mix(sky[1], tints[1], 45),
    };

    few_colors_choose(colors, ARRAYLEN(colors));
}

static void enter(int look)
{
    tell_colors(look);
    int farthest = LCD_WIDTH + LCD_HEIGHT * 6 / 10;

    memset(stars, 0, sizeof(*stars));
    stars->look = look;
    stars->time = random_below(TURN_TIME);
    stars->meteor.age = METEOR_TIME + 1;
    for (int i = 0; i < STARS; i++) {
        int light = random_below(256);
        /* evenly over the disc: more of them farther out */
        int part = MAX(random_below(1000), random_below(1000));
        stars->list[i] = (struct star){
            .angle = random_below(FULL_TURN),
            .distance = farthest * part / 1000,
            .light = 85 + light * light / 383,
            .tint = random_below(ARRAYLEN(tints)),
        };
    }
    paint_sky();
}

/* ---- drawing ---- */

static void draw_star(const struct star *star, int index)
{
    int angle = turned() + star->angle * 64;
    int x = UI_SUBPIXELS(POLE_X) +
            star->distance * fine_sine(angle + FULL_TURN / 4 * 64) / SINE_ONE;
    int y = UI_SUBPIXELS(POLE_Y) +
            star->distance * fine_sine(angle) / SINE_ONE;
    int twinkle = noise(stars->time * 2 + index * 700, index * 256) / 3;
    int light = star->light - star->light * twinkle / 255;
    int radius = 8 + star->light * SIZED_SUB(1) / 280;

    if (star->light > 235)              /* the few brightest have a halo */
        ui_circle_sub(x, y, radius * 3, tints[star->tint], light / 8);
    ui_circle_sub(x, y, radius, tints[star->tint], light);
}

/* A streak whose head runs ahead and whose tail follows */
static void draw_meteor(void)
{
    int age = stars->meteor.age * 256 / METEOR_TIME;
    int head = MIN(age * 3 / 2, 256), tail = MAX(age * 2 - 256, 0);

    if (age >= 256)
        return;
    for (int part = 0; part < 4; part++) {
        int from = tail + (head - tail) * part / 4;
        int to = tail + (head - tail) * (part + 1) / 4;
        ui_line_sub(UI_SUBPIXELS(stars->meteor.x) + stars->meteor.dx * from / 16,
                    UI_SUBPIXELS(stars->meteor.y) + stars->meteor.dy * from / 16,
                    UI_SUBPIXELS(stars->meteor.x) + stars->meteor.dx * to / 16,
                    UI_SUBPIXELS(stars->meteor.y) + stars->meteor.dy * to / 16,
                    SIZED_SUB(1) + 6, 0xF0F4FF,
                    (part + 1) * (256 - age) / 5);
    }
}

static void draw(void)
{
    struct hills ahead = hills();

    canvas_draw();
    for (int i = 0; i < STARS; i++)
        draw_star(&stars->list[i], i);
    draw_meteor();
    hills_draw(&ahead);
}

static void touch(int x, int y)
{
    if (stars->meteor.age > METEOR_TIME)
        send_meteor(x, y);
}

const struct scene stars_scene = {
    .name = AMBIENT_NIGHT_SKY,
    .action = AMBIENT_WISH,
    .looks = { AMBIENT_WINTER, AMBIENT_SUMMER, AMBIENT_NORTH },
    .swatch = { 0x10204A, 0xF0F0FF }, .frames_per_second = 12,
    .enter = enter, .tick = tick, .draw = draw, .touch = touch,
};
