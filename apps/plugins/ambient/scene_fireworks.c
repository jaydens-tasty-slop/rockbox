/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Fireworks over a lake, far enough away to be quiet. */
#include "scene.h"
#include "landscape.h"

#define ROCKETS     4
#define SPARKS      (UI_SMALL ? 32 : 40)
#define RISE_TIME   (HZ * 12 / 10)
#define BURST_TIME  (HZ * 26 / 10)
#define TRAIL_PIECES 2
#define SHORE       (LCD_HEIGHT * 80 / 100)

enum { SHAPE_BALL, SHAPE_RING, SHAPE_WILLOW, SHAPE_TWO_COLORS, SHAPES };

struct rocket {
    bool flies;
    int16_t x, y, start_x;              /* px: where it bursts */
    int16_t size;                       /* px: how far its sparks go */
    int age;                            /* ticks; the burst is at RISE_TIME */
    uint8_t shape, color;
    struct { int8_t x, y; } directions[SPARKS];     /* 127: all the way */
};

struct fireworks {
    struct rocket rockets[ROCKETS];
    int look, next_in;                  /* ticks */
    bool sky_is_due;
};
SCENE_STATE(fireworks);

static const ui_color sky[] = { 0x01020A, 0x060B20, 0x141C3C };
static const ui_color lake[] = { 0x0C1228, 0x03060F };
#define COLORS 6
static const ui_color looks[][COLORS] = {
    { 0xFF4858, 0xFFB030, 0x58E070, 0x40B0FF, 0xC070FF, 0xFFF0C0 },
    { 0xFFC048, 0xFFE8B0, 0xFFA020, 0xFFF4E0, 0xFFD070, 0xE8ECFF },
    { 0xFFA0B0, 0xFFD8A0, 0xA8E8C0, 0xA0D0FF, 0xD8B8FF, 0xFFF0E0 },
};

/* ---- the rockets ---- */

static void aim_sparks(struct rocket *rocket)
{
    for (int i = 0; i < SPARKS; i++) {
        int angle = i * FULL_TURN / SPARKS + random_below(FULL_TURN / SPARKS);
        /* a ball seen from the side: more sparks near its edge */
        int from_middle = 256 - random_below(16) * random_below(16);
        if (rocket->shape == SHAPE_RING)
            from_middle = 250;
        else if (rocket->shape == SHAPE_TWO_COLORS && i % 2)
            from_middle = 120;
        rocket->directions[i].x = cosine(angle) * from_middle / 2070;
        rocket->directions[i].y = sine(angle) * from_middle / 2070;
    }
}

static void launch(int x, int y)
{
    for (int i = 0; i < ROCKETS; i++) {
        struct rocket *rocket = &fireworks->rockets[i];
        if (rocket->flies)
            continue;
        *rocket = (struct rocket){
            .flies = true, .x = x, .y = y,
            .start_x = x + random_between(-LCD_WIDTH / 8, LCD_WIDTH / 8),
            .size = SIZED(random_between(52, 96)),
            .shape = random_below(SHAPES), .color = random_below(COLORS),
        };
        aim_sparks(rocket);
        return;
    }
}

/* How bright a burst is now, 0..256 */
static int burst_light(const struct rocket *rocket)
{
    int age = rocket->age - RISE_TIME;

    if (!rocket->flies || age < 0)
        return 0;
    return 256 - MIN(age * 256 / BURST_TIME, 256);
}

static ui_color rocket_color(const struct rocket *rocket)
{
    return rocket->shape == SHAPE_WILLOW
           ? 0xFFC060 : looks[fireworks->look][rocket->color];
}

/* A burst lights the sky, and the lake under it */
static void paint_sky(void)
{
    canvas_gradient(0, SHORE, sky, ARRAYLEN(sky));
    canvas_gradient(SHORE, LCD_HEIGHT, lake, ARRAYLEN(lake));
    for (int i = 0; i < ROCKETS; i++) {
        const struct rocket *rocket = &fireworks->rockets[i];
        int light = burst_light(rocket);
        ui_color color = rocket_color(rocket);
        if (!light)
            continue;
        canvas_glow(rocket->x, rocket->y, rocket->size * 3 / 2, color,
                    light * light / 700);
        canvas_glow(rocket->x, SHORE + (SHORE - rocket->y) / 4,
                    rocket->size * 2 / 3, color, light * light / 520);
    }
}

static void tick(int elapsed)
{
    fireworks->next_in -= elapsed * (128 + loudness()) / 128;
    if (fireworks->next_in <= 0) {
        fireworks->next_in = random_between(HZ, 4 * HZ);
        launch(LCD_WIDTH * random_between(18, 82) / 100,
               LCD_HEIGHT * random_between(16, 46) / 100);
    }
    for (int i = 0; i < ROCKETS; i++) {
        struct rocket *rocket = &fireworks->rockets[i];
        rocket->age += elapsed;
        if (rocket->age > RISE_TIME + BURST_TIME)
            rocket->flies = false;
    }
    /* the glow fades slowly: every other time will do */
    if (fireworks->sky_is_due)
        paint_sky();
    fireworks->sky_is_due = !fireworks->sky_is_due;
    scene_changed_all();
}

static void tell_colors(int look)
{
    ui_color colors[COLORS + 5] = { sky[0], sky[1], sky[2], lake[0] };

    memcpy(colors + 4, looks[look], sizeof(looks[look]));
    colors[COLORS + 4] = 0xFFC060;      /* a willow */
    few_colors_choose(colors, ARRAYLEN(colors));
}

static void enter(int look)
{
    tell_colors(look);
    memset(fireworks, 0, sizeof(*fireworks));
    fireworks->look = look;
    paint_sky();
}

/* ---- drawing ---- */

struct place { int x, y; };             /* 1/16 px */

/* It slows down as it rises */
static struct place rising_place(const struct rocket *rocket, int age)
{
    int left = 256 - MIN(MAX(age, 0) * 256 / RISE_TIME, 256);
    int down = left * left / 256;

    return (struct place){
        UI_SUBPIXELS(rocket->x) +
            (rocket->start_x - rocket->x) * down / 16,
        UI_SUBPIXELS(rocket->y) + (SHORE - rocket->y) * down / 16
    };
}

/* The sparks fly out, are held by the air, and sink; `age` 0..256 */
static struct place spark_place(const struct rocket *rocket, int spark,
                                int age)
{
    int left = 256 - age;
    int out = 256 - left * left / 256 * left / 256;
    int sinks = rocket->shape == SHAPE_WILLOW ? 90 : 34;

    return (struct place){
        UI_SUBPIXELS(rocket->x) + rocket->directions[spark].x *
            rocket->size / 8 * out / 256,
        UI_SUBPIXELS(rocket->y) + rocket->directions[spark].y *
            rocket->size / 8 * out / 256 +
            SIZED_SUB(sinks) * age / 256 * age / 256
    };
}

static void draw_trail(struct place from, struct place to, ui_color color,
                       int light)
{
    ui_line_sub(from.x, from.y, to.x, to.y, SIZED_SUB(3) / 2, color, light);
}

/* How far back in time its trail goes */
static int trail_length(const struct rocket *rocket)
{
    return rocket->shape == SHAPE_WILLOW ? 48 : 21;
}

/* A spark at `now`, with its trail */
static struct rect spark_bounds(const struct rocket *rocket, int spark,
                                int age, struct place now)
{
    struct place tail = spark_place(rocket, spark,
                                    MAX(age - trail_length(rocket), 0));
    struct rect r = { MIN(now.x, tail.x) / 16, MIN(now.y, tail.y) / 16,
                      abs(now.x - tail.x) / 16 + 1,
                      abs(now.y - tail.y) / 16 + 1 };

    return rect_inset(r, -SIZED(8), -SIZED(8));     /* it is bent */
}

/* In short pieces, brightest behind the spark: a long line costs as much as
 * the whole rectangle around it */
static void draw_spark_trail(const struct rocket *rocket, int spark, int age,
                             ui_color color, int light)
{
    int length = trail_length(rocket);
    struct place to = spark_place(rocket, spark, age);

    for (int piece = 1; piece <= TRAIL_PIECES; piece++) {
        int before = MAX(age - length * piece / TRAIL_PIECES, 0);
        struct place from = spark_place(rocket, spark, before);
        draw_trail(from, to, color, light / (piece + 1));
        to = from;
    }
}

static void draw_burst(const struct rocket *rocket)
{
    const ui_color *colors = looks[fireworks->look];
    int age = MIN((rocket->age - RISE_TIME) * 256 / BURST_TIME, 256);
    int light = MIN((256 - age) * 2, 255);

    for (int i = 0; i < SPARKS; i++) {
        ui_color color = rocket_color(rocket);
        /* some go on longer than others, and glitter at the end */
        int own_light = light - (i * 37 & 63) * age / 128;
        if (rocket->shape == SHAPE_TWO_COLORS && i % 2)
            color = colors[(rocket->color + 2) % COLORS];
        if (age < 40)
            color = ui_mix(0xFFFFFF, color, age * 100 / 40);
        if (own_light <= 0)
            continue;
        struct place now = spark_place(rocket, i, age);
        if (!ui_visible(spark_bounds(rocket, i, age, now)))
            continue;
        draw_spark_trail(rocket, i, age, color, own_light);
        ui_circle_sub(now.x, now.y, SIZED_SUB(5) / 4 + 2, color, own_light);
    }
}

static void draw_rocket(const struct rocket *rocket)
{
    if (rocket->age >= RISE_TIME)
        draw_burst(rocket);
    else
        draw_trail(rising_place(rocket, rocket->age - 12),
                   rising_place(rocket, rocket->age), 0xFFD8A0, 170);
}

static void draw(void)
{
    /* the far shore, a low dark strip */
    static const struct hills shore = {
        .base = SHORE - SIZED(9), .rise = SIZED(8), .phase = 210,
        .color = 0x010207,
    };
    struct rect land = { 0, 0, LCD_WIDTH, SHORE + 2 }, before;

    canvas_draw();
    before = ui_clip(land);
    for (int i = 0; i < ROCKETS; i++)
        if (fireworks->rockets[i].flies)
            draw_rocket(&fireworks->rockets[i]);
    hills_draw(&shore);
    ui_clip_restore(before);
}

static void touch(int x, int y)
{
    launch(x, MIN(y, SHORE - SIZED(50)));
}

const struct scene fireworks_scene = {
    .name = AMBIENT_FIREWORKS,
    .action = AMBIENT_LAUNCH,
    .looks = { AMBIENT_COLOURFUL, AMBIENT_GOLD, AMBIENT_PASTEL },
    .swatch = { 0x141C3C, 0xFF6070 }, .frames_per_second = 12,
    .enter = enter, .tick = tick, .draw = draw, .touch = touch,
};
