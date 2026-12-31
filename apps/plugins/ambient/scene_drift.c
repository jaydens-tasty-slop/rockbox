/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Leaves, blossom or snow that drifts down through still air. */
#include "scene.h"
#include "landscape.h"

#define PIECES     (UI_SMALL ? 26 : 44)
#define LEAVES     (UI_SMALL ? 12 : 16)
#define GUST_TIME  (2 * HZ)

enum { LOOK_LEAVES, LOOK_BLOSSOM, LOOK_SNOW };

struct piece {
    int x, y;                           /* 1/16 px */
    int16_t size;                       /* 1/16 px; the large ones are near */
    int16_t angle, phase;
    uint8_t color;
};

struct drift {
    struct piece pieces[PIECES];
    int look, count, time;
    int gust, gust_y;                   /* 1/16 px a second; px */
};
SCENE_STATE(drift);

static const struct {
    ui_color sky[4];
    ui_color sun;
    ui_color colors[4];
    uint8_t count, smallest, largest;   /* sizes in half pixels */
    uint8_t fall;                       /* px a second for the largest */
} looks[] = {
    { { 0xE8B468, 0xD08848, 0x8A5230, 0x3C2A20 }, 0xFFE0A0,
      { 0xD8481C, 0xF08A20, 0xF4C038, 0x9C3418 }, LEAVES, 10, 24, 34 },
    { { 0x88B8DC, 0xB8D0E4, 0xE8D4DC, 0xF0C4CC }, 0xFFFFFF,
      { 0xFFF0F4, 0xFFC8D8, 0xF8A8C0, 0xFFE0E8 }, PIECES * 3 / 4, 9, 19, 26 },
    { { 0x141C38, 0x283458, 0x50608C, 0x8890B4 }, 0x9098C0,
      { 0xFFFFFF, 0xF0F4FF, 0xE0E8FF, 0xFFFFFF }, PIECES, 3, 11, 30 },
};

/* ---- how they fall ---- */

static void place_piece(struct piece *piece, int y)
{
    int smallest = looks[drift->look].smallest;
    int largest = looks[drift->look].largest;

    *piece = (struct piece){
        .x = random_below(UI_SUBPIXELS(LCD_WIDTH)), .y = y,
        .size = SIZED_SUB(random_between(smallest, largest)) / 2,
        .angle = random_below(FULL_TURN), .phase = random_below(FULL_TURN),
        .color = random_below(4),
    };
}

static int part_of_largest(const struct piece *piece)
{
    return piece->size * 256 / SIZED_SUB(looks[drift->look].largest) * 2;
}

/* The wind is strongest at the height where the user made it */
static int wind_at(int y)
{
    int from_gust = abs(y / 16 - drift->gust_y);

    return drift->gust * MAX(LCD_HEIGHT / 2 - from_gust, 0) /
           (LCD_HEIGHT / 2);
}

static void move_piece(struct piece *piece, int elapsed)
{
    int swing = sine(piece->phase + drift->time * 3);
    int fall = SIZED_SUB(looks[drift->look].fall) * part_of_largest(piece) /
               256;
    int sideways = SIZED_SUB(20) * swing / SINE_ONE + wind_at(piece->y);

    /* it falls slower while it swings */
    fall = fall * (1400 - abs(swing) * 6 / 10) / SINE_ONE;
    piece->y += fall * elapsed / HZ;
    piece->x += sideways * elapsed / HZ;
    piece->angle += (sideways / 2 + 40) * elapsed / HZ;
    if (piece->y - 2 * piece->size > UI_SUBPIXELS(LCD_HEIGHT))
        place_piece(piece, -2 * SIZED_SUB(looks[drift->look].largest / 2));
    if (piece->x < -2 * piece->size)
        piece->x += UI_SUBPIXELS(LCD_WIDTH) + 4 * piece->size;
    else if (piece->x > UI_SUBPIXELS(LCD_WIDTH) + 2 * piece->size)
        piece->x -= UI_SUBPIXELS(LCD_WIDTH) + 4 * piece->size;
}

static void tick(int elapsed)
{
    drift->time += elapsed;
    drift->gust -= drift->gust * elapsed / GUST_TIME;
    if (happens_every(12 * HZ, elapsed)) {
        drift->gust = SIZED_SUB(random_between(-50, 50));
        drift->gust_y = random_below(LCD_HEIGHT);
    }
    for (int i = 0; i < drift->count; i++)
        move_piece(&drift->pieces[i], elapsed);
    scene_changed_all();
}

static void tell_colors(int look)
{
    const ui_color *sky = looks[look].sky, *pieces = looks[look].colors;
    const ui_color colors[] = {
        sky[0], sky[1], sky[2], sky[3], pieces[0], pieces[1], pieces[2],
        ui_mix(sky[0], looks[look].sun, 50), pieces[3],
        ui_mix(sky[0], sky[1], 50), ui_mix(sky[1], sky[2], 50),
        ui_mix(sky[2], sky[3], 50),
    };

    few_colors_choose(colors, ARRAYLEN(colors));
}

static void enter(int look)
{
    tell_colors(look);
    memset(drift, 0, sizeof(*drift));
    drift->look = look;
    drift->count = looks[look].count;
    for (int i = 0; i < drift->count; i++)
        place_piece(&drift->pieces[i],
                    random_below(UI_SUBPIXELS(LCD_HEIGHT)));
    canvas_gradient(0, LCD_HEIGHT, looks[look].sky, 4);
    canvas_glow(LCD_WIDTH * 3 / 10, LCD_HEIGHT / 4, LCD_WIDTH * 7 / 10,
                looks[look].sun, look == LOOK_LEAVES ? 80 : 50);
}

/* ---- drawing ---- */

/* None reaches further than twice its size */
static struct rect piece_bounds(const struct piece *piece)
{
    int reach = piece->size / 8 + 2;

    return (struct rect){ piece->x / 16 - reach, piece->y / 16 - reach,
                          2 * reach, 2 * reach };
}

/* A leaf is discs along its rib, thin at both ends; as it turns over, it is
 * seen from the side and gets narrow */
static void draw_leaf(const struct piece *leaf)
{
    static const uint8_t half_widths[] = { 2, 6, 9, 10, 9, 7, 5, 3, 1 };
    int parts = ARRAYLEN(half_widths);
    int along_x = cosine(leaf->angle) * leaf->size / SINE_ONE;
    int along_y = sine(leaf->angle) * leaf->size / SINE_ONE;
    int turned = 30 + abs(sine(leaf->phase + drift->time * 2)) * 70 / SINE_ONE;
    ui_color color = looks[LOOK_LEAVES].colors[leaf->color];
    ui_color rib = ui_mix(color, 0x401808, 45);

    for (int i = 0; i < parts; i++) {
        int along = i * 2 - (parts - 1);        /* -8..8 */
        int radius = leaf->size * half_widths[i] * turned / 2200;
        ui_circle_sub(leaf->x + along_x * along / 8,
                      leaf->y + along_y * along / 8, MAX(radius, 8), color,
                      255);
    }
    ui_line_sub(leaf->x - along_x * 13 / 8, leaf->y - along_y * 13 / 8,
                leaf->x + along_x * 7 / 8, leaf->y + along_y * 7 / 8,
                SIZED_SUB(1) + 4, rib, 220);
}

/* A petal is two discs, a wide and a narrow one */
static void draw_petal(const struct piece *petal)
{
    int turned = 40 + abs(sine(petal->phase + drift->time * 2)) * 60 / SINE_ONE;
    int along_x = cosine(petal->angle) * petal->size / SINE_ONE;
    int along_y = sine(petal->angle) * petal->size / SINE_ONE;
    ui_color color = looks[LOOK_BLOSSOM].colors[petal->color];
    ui_color shade = ui_mix(color, 0xE080A0, 35);

    ui_circle_sub(petal->x - along_x / 2, petal->y - along_y / 2,
                  petal->size * turned / 180, shade, 255);
    ui_circle_sub(petal->x + along_x / 4, petal->y + along_y / 4,
                  petal->size * turned / 125, color, 240);
}

/* The near flakes are out of focus */
static void draw_flake(const struct piece *flake)
{
    int near = part_of_largest(flake);

    if (near > 150)
        ui_circle_sub(flake->x, flake->y, flake->size * 5 / 4, 0xFFFFFF, 60);
    ui_circle_sub(flake->x, flake->y, flake->size * 3 / 4,
                  looks[LOOK_SNOW].colors[flake->color],
                  near > 150 ? 170 : 230);
}

static void draw_snowy_hills(void)
{
    static const struct hills far = {
        .base = LCD_HEIGHT * 80 / 100, .rise = LCD_HEIGHT / 14, .phase = 40,
        .color = 0x7C88B0, .trees = 11, .tree_color = 0x3A466C,
    }, near = {
        .base = LCD_HEIGHT * 92 / 100, .rise = LCD_HEIGHT / 22, .phase = 560,
        .color = 0xB4BEDC, .trees = 5, .tree_color = 0x1C2848,
    };

    hills_draw(&far);
    hills_draw(&near);
}

static void draw(void)
{
    static void (*const draw_piece[])(const struct piece *) = {
        [LOOK_LEAVES] = draw_leaf, [LOOK_BLOSSOM] = draw_petal,
        [LOOK_SNOW] = draw_flake,
    };

    canvas_draw();
    if (drift->look == LOOK_SNOW)
        draw_snowy_hills();
    for (int i = 0; i < drift->count; i++)
        if (ui_visible(piece_bounds(&drift->pieces[i])))
            draw_piece[drift->look](&drift->pieces[i]);
}

/* A gust from the side of the screen that was touched */
static void touch(int x, int y)
{
    drift->gust = SIZED_SUB(x < LCD_WIDTH / 2 ? 170 : -170);
    drift->gust_y = y;
}

const struct scene drift_scene = {
    .name = AMBIENT_DRIFT,
    .action = AMBIENT_GUST,
    .looks = { AMBIENT_LEAVES, AMBIENT_BLOSSOM, AMBIENT_SNOW },
    .swatch = { 0xD08848, 0xF4C038 }, .frames_per_second = 14,
    .enter = enter, .tick = tick, .draw = draw, .touch = touch,
};
