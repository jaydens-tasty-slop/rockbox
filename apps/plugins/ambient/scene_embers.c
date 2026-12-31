/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Embers: a bed of coals that glows in the cracks, flames over it, sparks.
 * The canvas holds heat; the palette makes fire of it. */
#include "scene.h"

#define BED_ROWS   (CANVAS_H / 4)
#define COALS      30
#define SPARKS     16
#define STIRS      4
#define STIR_TIME  (3 * HZ)
#define STIR_SIZE  (CANVAS_W / 5)

enum { LOOK_EMBERS, LOOK_FIRE, LOOK_DRIFTWOOD };

struct spark { int x, y, speed; int life, life_at_start; };     /* 1/16 px */
struct stir { int x, y, time_left; };                           /* dots */

/* The bed is heaped up by no more than this */
#define HEAP       (BED_ROWS / 3)

struct embers {
    int look;
    int time;                                   /* ticks */
    uint8_t bed_top[CANVAS_W];                  /* its first row */
    uint8_t glow[BED_ROWS][CANVAS_W];           /* 255 in a crack */
    struct spark sparks[SPARKS];
    struct stir stirs[STIRS];
    int next_stir;
};
SCENE_STATE(embers);

/* How high the flames reach, in dots */
static int flame_rows(void)
{
    return embers->look == LOOK_EMBERS ? CANVAS_H * 3 / 10 : CANVAS_H * 7 / 10;
}

static int first_row(void)
{
    return CANVAS_H - BED_ROWS - flame_rows();
}

/* ---- the coals ---- */

struct coal { int x, y; };

/* A crack is where the nearest coal and the next one are equally far */
static int crack_glow(const struct coal *coals, int x, int y)
{
    int nearest = 1 << 20, second = 1 << 20;

    for (int i = 0; i < COALS; i++) {
        int dx = x * 16 - coals[i].x, dy = (y * 16 - coals[i].y) * 3 / 2;
        int distance = dx * dx + dy * dy;
        if (distance < nearest) {
            second = nearest;
            nearest = distance;
        } else if (distance < second)
            second = distance;
    }
    /* near a crack this grows with the distance from it */
    int from_crack = (second - nearest) / (CANVAS_W * 2);
    return 255 * 24 / (24 + from_crack);
}

static void lay_coals(void)
{
    struct coal coals[COALS];

    for (int i = 0; i < COALS; i++) {
        int column = i % 6, row = i / 6;
        coals[i].x = (column * 2 + (row & 1)) * CANVAS_W * 16 / 11 +
                     random_between(-CANVAS_W, CANVAS_W);
        coals[i].y = row * BED_ROWS * 16 / 4 +
                     random_between(-BED_ROWS * 2, BED_ROWS * 2);
    }
    for (int y = 0; y < BED_ROWS; y++)
        for (int x = 0; x < CANVAS_W; x++)
            embers->glow[y][x] = crack_glow(coals, x, y);
    for (int x = 0; x < CANVAS_W; x++)
        embers->bed_top[x] = CANVAS_H - BED_ROWS +
                             noise(x * 1300 / CANVAS_W, 0) * HEAP / 256;
}

/* ---- sparks ---- */

static void light_spark(struct spark *spark, int x, int y)
{
    int life = random_between(HZ, 5 * HZ / 2);

    *spark = (struct spark){
        .x = UI_SUBPIXELS(x), .y = UI_SUBPIXELS(y),
        .speed = random_between(SIZED_SUB(35), SIZED_SUB(75)),
        .life = life, .life_at_start = life,
    };
}

static void light_sparks(int count, int x, int y, int spread)
{
    for (int i = 0; i < SPARKS && count > 0; i++)
        if (embers->sparks[i].life <= 0) {
            light_spark(&embers->sparks[i],
                        x + random_between(-spread, spread), y);
            count--;
        }
}

static void move_sparks(int elapsed)
{
    for (int i = 0; i < SPARKS; i++) {
        struct spark *spark = &embers->sparks[i];
        int drift = noise(spark->y / 2 + i * 999, embers->time) - 128;

        spark->life -= elapsed;
        spark->y -= spark->speed * elapsed / HZ;
        spark->x += drift * elapsed / 24;
    }
}

/* ---- heat ---- */

/* What the user stirred is hotter for a while, most in the middle */
static int stirred_heat(int x, int y)
{
    int heat = 0;

    for (int i = 0; i < STIRS; i++) {
        const struct stir *stir = &embers->stirs[i];
        int dx = x - stir->x, dy = y - stir->y;
        int inside = STIR_SIZE * STIR_SIZE - dx * dx - dy * dy;
        if (stir->time_left > 0 && inside > 0)
            heat += inside * 110 / (STIR_SIZE * STIR_SIZE) *
                    stir->time_left / STIR_TIME;
    }
    return heat;
}

static int flame_heat(int x, int y)
{
    int above_bed = CANVAS_H - BED_ROWS + HEAP - y;
    int height = above_bed * 256 / (flame_rows() + HEAP);
    int fuel = embers->look == LOOK_EMBERS ? -20 : 50;
    int from_middle = abs(2 * x - CANVAS_W) * 256 / CANVAS_W;
    int time = embers->time;

    /* the flames lean one way and another, more the higher they are */
    int lean = (noise(x * 500 / CANVAS_W, y * 300 / CANVAS_W + time) - 128) *
               MAX(height, 40) / 256;
    int across = x * 1500 / CANVAS_W + lean * 3;
    int large = noise(across, y * 1000 / CANVAS_W + time * 5);
    int small = noise(across * 2 + 777, y * 2200 / CANVAS_W + time * 9);

    return (large * 2 + small) / 2 + fuel + loudness() / 5 -
           MAX(height, 0) * 5 / 4 - from_middle * from_middle / 500 +
           MIN(height, 0) * 3;
}

static int bed_heat(int x, int y)
{
    int row = y - (CANVAS_H - BED_ROWS);
    int breath = noise(x * 1100 / CANVAS_W + embers->time / 5,
                       y * 1100 / CANVAS_W - embers->time / 3);
    int crack = embers->glow[row][x];

    return 24 + breath / 7 + crack * (60 + breath + loudness() / 3) / 330;
}

/* Where a frame takes long, every second dot of the flames is between its
 * neighbours: they are smooth */
static void flame_row(int y, int16_t *flames)
{
    int step = has_few_colors() ? 2 : 1;

    for (int x = 0; x <= CANVAS_W; x += step)
        flames[x] = flame_heat(x, y);
    for (int x = 1; x < CANVAS_W && step == 2; x += 2)
        flames[x] = (flames[x - 1] + flames[x + 1]) / 2;
}

static void heat_row(int y)
{
    uint8_t *heat = canvas.level[y];
    int16_t flames[CANVAS_W + 1];

    flame_row(y, flames);
    for (int x = 0; x < CANVAS_W; x++) {
        int value = 0;
        if (y >= embers->bed_top[x])
            value = bed_heat(x, y);
        value = MAX(value, flames[x]);
        if (value > 20)
            value += stirred_heat(x, y);
        heat[x] = ui_clamp(value, 0, 255);
    }
}

/* ---- the scene ---- */

static const struct palette_stop fire[] = {
    { 0, 0x050102 }, { 40, 0x240502 }, { 90, 0x7C1402 }, { 140, 0xDB4A06 },
    { 185, 0xFF9A1C }, { 225, 0xFFD468 }, { 255, 0xFFF3CC },
};
/* Salt in the wood burns green and blue */
static const struct palette_stop driftwood[] = {
    { 0, 0x010306 }, { 40, 0x07142E }, { 90, 0x123C86 }, { 140, 0x1E8CB4 },
    { 185, 0x58D0A0 }, { 225, 0xF2C878 }, { 255, 0xFFF3DC },
};

static void tick(int elapsed)
{
    int bed_top = LCD_HEIGHT - BED_ROWS * CANVAS_SCALE;
    int spark_every = embers->look == LOOK_EMBERS ? HZ : HZ / 3;

    embers->time += elapsed;
    move_sparks(elapsed);
    if (happens_every(spark_every, elapsed))
        light_sparks(1, LCD_WIDTH / 2, bed_top, LCD_WIDTH / 3);
    for (int i = 0; i < STIRS; i++)
        embers->stirs[i].time_left -= elapsed;
    for (int y = first_row(); y < CANVAS_H; y++)
        heat_row(y);
    scene_changed_all();
}

static void enter(int look)
{
    memset(embers, 0, sizeof(*embers));
    memset(&canvas, 0, sizeof(canvas));
    embers->look = look;
    embers->time = random_below(100000);
    canvas_set_palette(look == LOOK_DRIFTWOOD ? driftwood : fire);
    lay_coals();
    tick(1);
}

static void draw(void)
{
    canvas_draw_levels();
    for (int i = 0; i < SPARKS; i++) {
        const struct spark *spark = &embers->sparks[i];
        int light = spark->life * 256 / MAX(spark->life_at_start, 1);
        if (light <= 0)
            continue;
        ui_circle_sub(spark->x, spark->y, SIZED_SUB(3), 0xFF5A10, light / 4);
        ui_circle_sub(spark->x, spark->y, SIZED_SUB(5) / 4 + 2, 0xFFC860,
                      MIN(light * 3 / 2, 255));
    }
}

static void touch(int x, int y)
{
    struct stir *stir = &embers->stirs[embers->next_stir];

    embers->next_stir = (embers->next_stir + 1) % STIRS;
    *stir = (struct stir){ x / CANVAS_SCALE, y / CANVAS_SCALE, STIR_TIME };
    light_sparks(4, x, y, SIZED(16));
}

const struct scene embers_scene = {
    .name = AMBIENT_EMBERS,
    .action = AMBIENT_STIR,
    .looks = { AMBIENT_EMBERS, AMBIENT_OPEN_FIRE, AMBIENT_DRIFTWOOD },
    .swatch = { 0x9C2404, 0xFFB040 }, .frames_per_second = 12,
    .enter = enter, .tick = tick, .draw = draw, .touch = touch,
};
