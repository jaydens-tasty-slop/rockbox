/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "garden.h"
#include "lib/appearance.h"
#include "../common/shell.h"

/* Everything is placed in 1/16 of a pixel (UI_SUBPIXELS), so that slow
 * things move smoothly */
#define PIXEL UI_SUBPIXELS(1)

/* A length in the world, on the screen */
static int scaled(int length)
{
    return length * (LCD_WIDTH / 8) / (WORLD_WIDTH / 128);
}

/* ---- colours ---- */

/* The sky from the ground up */
#define SKIES 5
static const struct { int height; ui_color dark, light; } skies[SKIES] = {
    { 0,          0x0C2B22, 0xDDF0C4 },
    { 10 * METRE, 0x0F3340, 0xC6EBDD },
    { 22 * METRE, 0x1B2C5A, 0xB4DDF4 },
    { 38 * METRE, 0x241B4E, 0x9FBFF2 },
    { 60 * METRE, 0x07071A, 0xC2AEEB },
};

static struct {
    ui_color drop, drop_edge, shine, eye;
    ui_color leaf, leaf_vein, dry, dry_vein, bud, bud_heart;
    ui_color beetle, beetle_dark, thorn, thorn_tip, seed, vine, mote;
} paint;
static bool is_dark;

static void choose_paint(void)
{
    is_dark = appearance_dark();
    paint.drop        = is_dark ? 0x7FDCFF : 0x3FA9E8;
    paint.drop_edge   = is_dark ? 0x3B9FD6 : 0x1F7CC0;
    paint.shine       = 0xFFFFFF;
    paint.eye         = is_dark ? 0x0B2233 : 0x0B2233;
    paint.leaf        = is_dark ? 0x57B368 : 0x4B9E4F;
    paint.leaf_vein   = is_dark ? 0x9BDD8E : 0x9FD98A;
    paint.dry         = is_dark ? 0xC58B47 : 0xB87833;
    paint.dry_vein    = is_dark ? 0x7E5326 : 0x7E5326;
    paint.bud         = is_dark ? 0xF28BB4 : 0xE0608F;
    paint.bud_heart   = 0xFFD86B;
    paint.beetle      = is_dark ? 0xF0765A : 0xD9502F;
    paint.beetle_dark = is_dark ? 0x2B1A2C : 0x2B1A2C;
    paint.thorn       = is_dark ? 0xB46BD6 : 0x7A3E9E;
    paint.thorn_tip   = is_dark ? 0xE9C4FF : 0x4E2270;
    paint.seed        = is_dark ? 0xFFF6DC : 0xFFFFFF;
    paint.vine        = is_dark ? 0x3E7F52 : 0x7DBB6C;
    paint.mote        = is_dark ? 0xBFE9FF : 0xFFFFFF;
}

static ui_color sky_at(int height)
{
    int i = 1;

    while (i < SKIES - 1 && height > skies[i].height)
        i++;
    int percent = (height - skies[i - 1].height) /
                  ((skies[i].height - skies[i - 1].height) / 100);
    return is_dark ? ui_mix(skies[i - 1].dark, skies[i].dark, percent)
                   : ui_mix(skies[i - 1].light, skies[i].light, percent);
}

/* ---- the background ---- */

enum { BAND = LCD_HEIGHT / 40 };        /* rows of one colour */

static void draw_sky(int camera)
{
    for (int y = 0; y < LCD_HEIGHT; y += BAND) {
        struct rect band = { 0, y, LCD_WIDTH, BAND };

        if (ui_visible(band))
            ui_fill(band, sky_at(camera + (LCD_HEIGHT - y) *
                                 (VIEW_HEIGHT / LCD_HEIGHT)));
    }
}

/* Drops of light far behind, that pass at a third of the speed */
static void draw_motes(int camera)
{
    enum { MOTES = 7 };
    int cycle = LCD_HEIGHT + LCD_HEIGHT / 4;
    int passed = scaled(camera) / PIXEL / 3;

    for (int i = 0; i < MOTES; i++) {
        int radius = LCD_WIDTH * (3 + i * 5 % 7) / 128;
        int x = (i * 53 + 17) % 128 * LCD_WIDTH / 128;
        int y = (i * 71 * LCD_HEIGHT / 160 + passed) % cycle -
                LCD_HEIGHT / 8;

        ui_circle_alpha(x, y, radius, paint.mote, 14 + i * 5);
    }
}

/* A vine up each side, with a slow wave in it */
static void draw_vine(int camera, int x, int phase)
{
    enum { PIECE = LCD_HEIGHT / 8 };
    int passed = scaled(camera) / PIXEL * 2 / 3;
    int first = passed / PIECE;
    int from_x = 0, from_y = 0;

    for (int i = 0; i <= LCD_HEIGHT / PIECE + 2; i++) {
        int swing = sine(DEGREES((first + i) * 47 + phase)) *
                    (LCD_WIDTH / 24) / 1000;
        int to_x = x + swing;
        int to_y = LCD_HEIGHT - (i - 1) * PIECE + passed % PIECE;

        if (i > 0)
            ui_line(from_x, from_y, to_x, to_y, LCD_WIDTH / 64, paint.vine);
        from_x = to_x;
        from_y = to_y;
    }
}

/* ---- leaves, buds and beetles ---- */

/* One pixel wide, from top to bottom in sixteenths, its ends in part */
static void draw_column(int x, int top, int bottom, ui_color color)
{
    int first = (top + PIXEL - 1) / PIXEL, last = bottom / PIXEL;

    if (last < first)
        return;
    ui_fill((struct rect){ x, first, 1, last - first }, color);
    ui_fill_alpha((struct rect){ x, first - 1, 1, 1 }, color,
                  (first * PIXEL - top) * 255 / PIXEL);
    ui_fill_alpha((struct rect){ x, last, 1, 1 }, color,
                  (bottom - last * PIXEL) * 255 / PIXEL);
}

/* A leaf seen from the side: flat above, round below, its ends hang a
 * little. x is its middle and y its upper side. */
static void draw_leaf(int x, int y, int half_width, ui_color color,
                      ui_color vein)
{
    int middle = x / PIXEL, columns = half_width / PIXEL;
    int thickness = half_width * 2 / 5;

    for (int dx = -columns; dx <= columns; dx++) {
        int square = dx * dx * 256 / (columns * columns);
        int top = y + thickness * square / 512;
        int depth = thickness * (256 - square) / 256;

        draw_column(middle + dx, top, top + depth, color);
    }
    ui_line_sub(x - half_width * 3 / 5, y + thickness / 3,
                x + half_width * 3 / 5, y + thickness / 3,
                MAX(thickness / 5, PIXEL), vein, 200);
}

static void draw_petal(int x, int y, int dx, int dy, int size)
{
    ui_line_sub(x, y, x + dx, y + dy, size, paint.bud, 255);
}

static void draw_bud(int x, int y, const struct foothold *bud)
{
    int size = scaled(bud->half_width);

    y += size / 2;
    ui_line_sub(x, y + size / 2, x, y + size, size / 6, paint.leaf, 255);
    if (bud->is_open) {
        for (int side = -1; side <= 1; side += 2) {
            draw_petal(x, y, side * size, 0, size / 2);
            draw_petal(x, y, side * size * 2 / 3, -size / 3, size / 2);
        }
        ui_circle_sub(x, y, size / 3, paint.bud_heart, 255);
    } else {
        draw_petal(x - size / 4, y, -size / 5, -size / 6, size * 3 / 4);
        draw_petal(x + size / 4, y, size / 5, -size / 6, size * 3 / 4);
        draw_petal(x, y, 0, size / 4, size * 3 / 4);
        ui_line_sub(x, y - size / 3, x, y + size / 4, PIXEL,
                    paint.bud_heart, 255);
    }
}

static void draw_beetle(int x, int y, const struct foothold *beetle)
{
    int size = scaled(beetle->half_width);
    int ahead = beetle->speed > 0 ? 1 : -1;
    int thickness = size * 3 / 4, middle = y + thickness / 2;

    for (int leg = -1; leg <= 1; leg++)
        ui_line_sub(x + leg * size / 2, middle, x + leg * size * 3 / 5,
                    middle + thickness * 3 / 4, PIXEL * 3 / 2,
                    paint.beetle_dark, 255);
    ui_circle_sub(x + ahead * size, middle + PIXEL, thickness * 2 / 5,
                  paint.beetle_dark, 255);
    ui_line_sub(x - size * 3 / 5, middle, x + size * 3 / 5, middle,
                thickness, paint.beetle, 255);
    ui_circle_sub(x - size / 2, middle, thickness / 6, paint.beetle_dark,
                  255);
    ui_circle_sub(x + size / 2, middle, thickness / 6, paint.beetle_dark,
                  255);
    ui_line_sub(x, y + PIXEL, x, y + thickness - PIXEL, PIXEL,
                paint.beetle_dark, 255);
}

/* ---- what floats ---- */

static void draw_thorn(int x, int y)
{
    int size = scaled(FLOATER_REACH);

    for (int angle = 0; angle < DEGREES(360); angle += DEGREES(45))
        ui_line_sub(x, y, x + cosine(angle) * size / 1000,
                    y + sine(angle) * size / 1000, PIXEL * 3 / 2,
                    paint.thorn_tip, 255);
    ui_circle_sub(x, y, size * 3 / 5, paint.thorn, 255);
}

/* A drop with its tip up: circles that grow smaller */
static void draw_raindrop(int x, int y, int size, ui_color color)
{
    ui_circle_sub(x, y + size / 4, size * 3 / 4, color, 255);
    ui_circle_sub(x, y - size / 3, size * 2 / 5, color, 255);
    ui_circle_sub(x, y - size * 3 / 4, size / 5, color, 255);
}

static void draw_seed(int x, int y, int size)
{
    ui_line_sub(x, y + size, x, y, PIXEL, paint.seed, 200);
    for (int angle = -DEGREES(160); angle <= -DEGREES(20);
         angle += DEGREES(28))
        ui_line_sub(x, y, x + cosine(angle) * size / 1000,
                    y + sine(angle) * size / 1000, PIXEL, paint.seed, 220);
}

/* ---- the drop ---- */

#define SQUASH_STEPS 7

static int squash;                      /* steps left of being flat */
static int look;                        /* where it steers, -1000..1000 */

/* It drags a tail behind when it is fast, and lies flat when it lands */
static void draw_drop(int x, int y, int radius, int speed_x, int speed_y)
{
    enum { TAIL = 3 };
    int flat = squash * radius / (2 * SQUASH_STEPS);
    int middle = y - radius + flat;

    for (int i = TAIL; i > 0; i--)
        ui_circle_sub(x - speed_x * i * radius / 2600,
                      middle + speed_y * i * radius / 2600,
                      radius * (TAIL + 1 - i) / (TAIL + 1), paint.drop_edge,
                      255);
    if (flat > PIXEL / 2)
        ui_line_sub(x - flat, middle, x + flat, middle, 2 * (radius - flat),
                    paint.drop, 255);
    else
        ui_circle_sub(x, middle, radius, paint.drop, 255);

    ui_circle_sub(x - radius / 2, middle - radius / 2, radius / 5,
                  paint.shine, 220);
    for (int side = -1; side <= 1; side += 2)
        ui_circle_sub(x + side * radius * 2 / 5 + look * radius / 4000,
                      middle - radius / 12, MAX(radius / 6, PIXEL * 3 / 4),
                      paint.eye, 255);
}

/* ---- splashes ---- */

#define SPECKS       6
#define SPECK_STEPS  16

static struct { int x, y, speed_x, speed_y; } specks[SPECKS];
static int speck_steps;                 /* left */
static ui_color speck_color;

static void splash(const struct climb *climb, ui_color color)
{
    speck_color = color;
    speck_steps = SPECK_STEPS;
    for (int i = 0; i < SPECKS; i++) {
        specks[i].x = climb->x;
        specks[i].y = climb->y + UNIT;
        specks[i].speed_x = (2 * i - SPECKS + 1) * 70;
        specks[i].speed_y = 260 + i % 3 * 90;
    }
}

static void move_specks(void)
{
    if (speck_steps == 0)
        return;
    speck_steps--;
    for (int i = 0; i < SPECKS; i++) {
        specks[i].x += specks[i].speed_x;
        specks[i].y += specks[i].speed_y;
        specks[i].speed_y -= 30;
    }
}

/* ---- the scene ---- */

static int camera;                      /* the one being drawn */

static int screen_x(int x)
{
    return scaled(x);
}

static int screen_y(int y)
{
    return UI_SUBPIXELS(LCD_HEIGHT) - scaled(y - camera);
}

static void draw_foothold(const struct foothold *foothold)
{
    int x = screen_x(foothold->x), y = screen_y(foothold->y);
    int half_width = scaled(foothold->half_width);

    switch (foothold->kind) {
    case BUD:
        draw_bud(x, y, foothold);
        break;
    case BEETLE:
        draw_beetle(x, y, foothold);
        break;
    case DRY_LEAF:
        draw_leaf(x, y, half_width, paint.dry, paint.dry_vein);
        break;
    default:
        draw_leaf(x, y, half_width, paint.leaf, paint.leaf_vein);
        break;
    }
}

static void draw_floater(const struct floater *floater)
{
    int x = screen_x(floater->x), y = screen_y(floater->y);
    int size = scaled(FLOATER_REACH);

    if (floater->kind == THORN)
        draw_thorn(x, y);
    else if (floater->kind == RAINDROP)
        draw_raindrop(x, y, size * 4 / 5, paint.drop);
    else if (floater->kind == SEED)
        draw_seed(x, y, size);
}

/* The drop, and once more where it comes in at the other side */
static void draw_drop_around(const struct climb *climb)
{
    int radius = scaled(drop_radius(climb)), y = screen_y(climb->y);
    bool blinks = climb->safe_steps / 4 % 2;

    if (blinks)
        return;
    for (int side = -1; side <= 1; side++) {
        int x = screen_x(climb->x + side * WORLD_WIDTH);

        if (x < -2 * radius || x > UI_SUBPIXELS(LCD_WIDTH) + 2 * radius)
            continue;
        draw_drop(x, y, radius, climb->speed_x, climb->speed_y);
        if (climb->lift_steps > 0)
            draw_seed(x, y - 3 * radius, radius * 3 / 2);
    }
}

static struct rect height_rect(void)
{
    struct rect area = ui_screen_area();

    area = rect_cut_top(&area, ui_metrics.text + ui_metrics.gap);
    return rect_cut_left(&area, area.w / 2);
}

/* How high, and the water left */
static void draw_score(const struct climb *climb)
{
    struct rect r = height_rect();
    int decimetres = climb->highest / (METRE / 10);
    int size = UI_SUBPIXELS(ui_metrics.text) * 2 / 5;
    char text[16];

    rb->snprintf(text, sizeof(text), "%d.%d m", decimetres / 10,
                 decimetres % 10);
    ui_text(r, text, is_dark ? 0xFFFFFF : 0x15302A, UI_LEFT);
    for (int i = 0; i < MAX_WATER; i++)
        draw_raindrop(UI_SUBPIXELS(rect_right(ui_screen_area())) -
                      size * (2 + 5 * i) / 2, UI_SUBPIXELS(rect_mid_y(r)),
                      size, i < climb->water
                      ? paint.drop : ui_mix(sky_at(camera), paint.drop, 25));
}

void garden_draw(const struct climb *climb)
{
    camera = climb->camera;
    draw_sky(camera);
    draw_motes(camera);
    draw_vine(camera, LCD_WIDTH / 14, 0);
    draw_vine(camera, LCD_WIDTH - LCD_WIDTH / 12, 130);
    for (int i = 0; i < MAX_FOOTHOLDS; i++)
        if (climb->footholds[i].half_width)
            draw_foothold(&climb->footholds[i]);
    for (int i = 0; i < MAX_FLOATERS; i++)
        draw_floater(&climb->floaters[i]);
    for (int i = 0; i < SPECKS && speck_steps > 0; i++)
        ui_circle_sub(screen_x(specks[i].x), screen_y(specks[i].y),
                      scaled(UNIT), speck_color, speck_steps * 15);
    draw_drop_around(climb);
    draw_score(climb);
}

/* ---- what moves ---- */

/* The rectangle around a thing of the world, `reach` each way */
static struct rect around(int x, int y, int reach)
{
    int left = (screen_x(x) - scaled(reach)) / PIXEL - 1;
    int top = (screen_y(y) - scaled(reach)) / PIXEL - 1;
    int size = 2 * scaled(reach) / PIXEL + 3;

    return (struct rect){ left, top, size, size };
}

static struct {
    int camera, highest, water;
    struct rect drop, specks, movers[MAX_FOOTHOLDS], floaters[MAX_FLOATERS];
} drawn;

/* A drop at the edge of the world is at both sides: the whole width */
static struct rect drop_rect(const struct climb *climb)
{
    int reach = drop_radius(climb) * (climb->lift_steps > 0 ? 5 : 3);
    struct rect r = around(climb->x, climb->y, reach);

    if (r.x < 0 || rect_right(r) > LCD_WIDTH) {
        r.x = 0;
        r.w = LCD_WIDTH;
    }
    return r;
}

static bool moves(const struct foothold *foothold)
{
    return foothold->speed || foothold->fall_speed || foothold->is_open;
}

static void redraw_things(const struct climb *climb)
{
    redraw_moved(&drawn.drop, drop_rect(climb));
    if (speck_steps > 0 || !rect_is_empty(drawn.specks))
        redraw_moved(&drawn.specks, speck_steps > 0
                     ? around(specks[SPECKS / 2].x, specks[0].y, 24 * UNIT)
                     : (struct rect){ 0, 0, 0, 0 });
    for (int i = 0; i < MAX_FOOTHOLDS; i++) {
        const struct foothold *foothold = &climb->footholds[i];

        if (moves(foothold))
            redraw_moved(&drawn.movers[i],
                         around(foothold->x, foothold->y,
                                foothold->half_width * 3 / 2));
    }
    for (int i = 0; i < MAX_FLOATERS; i++) {
        const struct floater *floater = &climb->floaters[i];

        if (floater->kind == RAINDROP)
            redraw_moved(&drawn.floaters[i], around(floater->x, floater->y,
                                                    2 * FLOATER_REACH));
    }
}

void garden_redraw(const struct climb *climb)
{
    camera = climb->camera;
    if (camera != drawn.camera || climb->water != drawn.water ||
        climb->happened >= DRANK)
        ui_redraw();
    else if (climb->highest != drawn.highest)
        ui_redraw_rect(height_rect());
    redraw_things(climb);
    drawn.camera = camera;
    drawn.highest = climb->highest;
    drawn.water = climb->water;
}

void garden_step(const struct climb *climb, int steering)
{
    static const ui_color *const splash_colors[] = {
        [BOUNCED] = &paint.drop, [THROWN] = &paint.bud_heart,
        [DRANK] = &paint.drop, [PRICKED] = &paint.thorn,
        [LIFTED] = &paint.seed,
    };

    look = ui_clamp(steering, -1000, 1000);
    if (squash > 0)
        squash--;
    move_specks();
    if (climb->happened == QUIET)
        return;
    splash(climb, *splash_colors[climb->happened]);
    if (climb->happened == BOUNCED || climb->happened == THROWN)
        squash = SQUASH_STEPS;
}

void garden_begin(void)
{
    choose_paint();
    memset(&drawn, 0, sizeof(drawn));
    speck_steps = squash = look = 0;
}

void garden_picture(struct rect r)
{
    struct rect previous = ui_clip(r);
    int size = MIN(r.w / 2, r.h), x = UI_SUBPIXELS(rect_mid_x(r));
    int ground = UI_SUBPIXELS(rect_bottom(r)) - UI_SUBPIXELS(size) / 4;

    choose_paint();
    squash = look = 0;
    ui_fill_round(r, ui_metrics.radius, sky_at(4 * METRE));
    ui_circle_alpha(r.x + r.w / 5, r.y + r.h / 3, size / 6, paint.mote, 30);
    ui_circle_alpha(rect_right(r) - r.w / 6, r.y + r.h / 2, size / 5,
                    paint.mote, 24);
    draw_leaf(x, ground, UI_SUBPIXELS(size) / 2, paint.leaf,
              paint.leaf_vein);
    draw_drop(x, ground - UI_SUBPIXELS(size) / 6, UI_SUBPIXELS(size) / 4,
              0, -900);
    ui_clip_restore(previous);
}
