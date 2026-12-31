/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "tray.h"
#include "lib/appearance.h"
#include "lib/tilt/angle.h"
#include "../common/shell.h"

#define PIXEL UI_SUBPIXELS(1)

/* The tray fills the width, and the rest above it tells the time */
enum {
    MARGIN = 4,
    CELL_BY_WIDTH = (LCD_WIDTH - 2 * MARGIN) / TRAY_COLUMNS,
    CELL_BY_HEIGHT = (LCD_HEIGHT - 2 * MARGIN - 14) / TRAY_ROWS,
    CELL_PIXELS = CELL_BY_WIDTH < CELL_BY_HEIGHT ? CELL_BY_WIDTH
                                                 : CELL_BY_HEIGHT,
};

static struct {
    ui_color wood, grain, rim, wall, wall_edge, shadow;
    ui_color hole, hole_edge, goal, goal_edge;
    ui_color marble, marble_edge, swirl, shine, text;
} paint;

static void choose_paint(void)
{
    bool dark = appearance_dark();

    paint.wood        = dark ? 0x5B3E2B : 0xE3BC84;
    paint.grain       = dark ? 0x452D1E : 0xC99B5E;
    paint.rim         = dark ? 0x23160F : 0x8A5A33;
    paint.wall        = dark ? 0xD3A66A : 0x7A4A28;
    paint.wall_edge   = dark ? 0xF0CB92 : 0xA46A3D;
    paint.shadow      = 0x000000;
    paint.hole        = dark ? 0x0B0705 : 0x2A1A10;
    paint.hole_edge   = dark ? 0x8A6445 : 0xFBE3B9;
    paint.goal        = dark ? 0x2F8F63 : 0x2E9E68;
    paint.goal_edge   = dark ? 0x9BE8BF : 0xE4FFE9;
    paint.marble      = dark ? 0x5FB4FF : 0x2F7FE0;
    paint.marble_edge = dark ? 0x2467B8 : 0x174C99;
    paint.swirl       = dark ? 0xFFE9A8 : 0xFFD166;
    paint.shine       = 0xFFFFFF;
    paint.text        = dark ? 0xF3DDBE : 0xFFF1DC;
}

/* A tray at any size: its top left and a cell's side in pixels */
struct place { int x, y, cell; };

static struct place whole_screen(void)
{
    return (struct place){
        (LCD_WIDTH - CELL_PIXELS * TRAY_COLUMNS) / 2,
        LCD_HEIGHT - MARGIN - CELL_PIXELS * TRAY_ROWS, CELL_PIXELS,
    };
}

/* Thousandths of a cell, in sixteenths of a pixel */
static int scaled(const struct place *place, int thousandths)
{
    return thousandths * place->cell * PIXEL / 1000;
}

static int across(const struct place *place, int x)
{
    return place->x * PIXEL + x / 64 * place->cell * PIXEL / (CELL / 64);
}

static int down(const struct place *place, int y)
{
    return place->y * PIXEL + y / 64 * place->cell * PIXEL / (CELL / 64);
}

/* ---- the wood ---- */

static void draw_wood(const struct place *place, int columns, int rows)
{
    struct rect wood = {
        place->x, place->y, columns * place->cell, rows * place->cell,
    };
    int apart = MAX(place->cell / 4, 4);

    ui_fill_round(rect_inset(wood, -MARGIN + 1, -MARGIN + 1), MARGIN,
                  paint.rim);
    ui_fill(wood, paint.wood);
    /* the grain: streaks of uneven length */
    for (int i = 0; i * apart < wood.h; i++) {
        int start = i * 37 % 23 * wood.w / 40;
        int length = wood.w / 4 + i * 29 % 17 * wood.w / 40;
        struct rect streak = {
            wood.x + start, wood.y + i * apart + i % 3,
            MIN(length, wood.w - start), 1,
        };

        ui_fill_alpha(streak, paint.grain, 90 + i * 31 % 70);
    }
}

static void draw_hole(const struct place *place, int x, int y)
{
    int radius = scaled(place, HOLE_RADIUS);

    x = across(place, x);
    y = down(place, y);
    ui_circle_sub(x, y + PIXEL * 3 / 4, radius, paint.hole_edge, 200);
    ui_circle_sub(x, y, radius, paint.hole, 255);
}

static void draw_goal(const struct place *place, int cell)
{
    int x = across(place, cell_x(cell)), y = down(place, cell_y(cell));

    ui_circle_sub(x, y, scaled(place, 380), paint.goal, 255);
    ui_circle_sub(x, y, scaled(place, 250), paint.goal_edge, 255);
    ui_circle_sub(x, y, scaled(place, 170), paint.goal, 255);
}

/* From one corner of the net of cells to the next, right or down */
static struct rect wall_rect(const struct place *place, int column, int row,
                             bool upright)
{
    int half = MAX(place->cell * WALL_RADIUS / 1000, 1);
    int x = place->x + column * place->cell;
    int y = place->y + row * place->cell;

    return upright ? (struct rect){ x - half, y - half, 2 * half,
                                    place->cell + 2 * half }
                   : (struct rect){ x - half, y - half,
                                    place->cell + 2 * half, 2 * half };
}

/* All shadows come first, then all walls: `part` says which */
enum wall_part { SHADOWS, WALLS };

static void draw_wall(struct rect wall, enum wall_part part)
{
    int light = MAX(wall.w < wall.h ? wall.w / 4 : wall.h / 4, 1);

    if (part == SHADOWS) {
        /* walls overlap at their ends, and shadows shouldn't: twice is
         * darker */
        if (wall.w > wall.h)
            wall.w -= wall.h;
        else
            wall.h -= wall.w;
        ui_fill_alpha(rect_offset(wall, light, light + 1), paint.shadow, 70);
        return;
    }
    ui_fill(wall, paint.wall);
    if (wall.w > wall.h)
        ui_fill(rect_cut_top(&wall, light), paint.wall_edge);
    else
        ui_fill(rect_cut_left(&wall, light), paint.wall_edge);
}

static void draw_walls(const struct place *place,
                       const struct tray_level *level, enum wall_part part)
{
    for (int i = 0; i < TRAY_COLUMNS * TRAY_ROWS; i++) {
        int column = i % TRAY_COLUMNS, row = i / TRAY_COLUMNS;

        if (column < TRAY_COLUMNS - 1 && wall_right_of(level, column, row))
            draw_wall(wall_rect(place, column + 1, row, true), part);
        if (row < TRAY_ROWS - 1 && wall_below(level, column, row))
            draw_wall(wall_rect(place, column, row + 1, false), part);
    }
}

/* ---- the marble ---- */

/* A coloured spot on the marble's surface, 1024 from its middle: it goes
 * round as the marble rolls, and shows while it is on the near side */
static struct { int x, y, z; } swirl;
static struct marble rolled_to;
static struct rect marble_was;
static char time_was[12];

/* Turn a and b of the spot by a small angle, in 1/1024 */
static void turn(int *a, int *b, int angle)
{
    int before = *a;

    *a += *b * angle / 1024;
    *b -= before * angle / 1024;
}

static void turn_swirl(int distance_x, int distance_y)
{
    const int radius = CELL * MARBLE_RADIUS / 1000 / 1024;
    int length;

    turn(&swirl.x, &swirl.z, distance_x / radius);
    turn(&swirl.y, &swirl.z, distance_y / radius);
    /* small turns one after another make it longer */
    length = MAX(ui_square_root(swirl.x * swirl.x + swirl.y * swirl.y +
                                swirl.z * swirl.z), 1);
    swirl.x = swirl.x * 1024 / length;
    swirl.y = swirl.y * 1024 / length;
    swirl.z = swirl.z * 1024 / length;
}

void tray_roll(const struct tray_view *view)
{
    turn_swirl(view->marble.x - rolled_to.x, view->marble.y - rolled_to.y);
    rolled_to = view->marble;
}

static void draw_marble(const struct place *place, int x, int y, int sunk)
{
    int radius = scaled(place, MARBLE_RADIUS) * (2 * TRAY_SUNK - sunk) /
                 (2 * TRAY_SUNK);
    int opacity = 255 - 255 * sunk / TRAY_SUNK;
    int reach = radius * 5 / 8;

    x = across(place, x);
    y = down(place, y);
    if (sunk == 0)
        ui_circle_sub(x + radius / 4, y + radius / 3, radius, paint.shadow,
                      70);
    ui_circle_sub(x, y, radius, paint.marble_edge, opacity);
    ui_circle_sub(x - radius / 10, y - radius / 10, radius * 7 / 8,
                  paint.marble, opacity);
    if (swirl.z > 0)
        ui_circle_sub(x + swirl.x * reach / 1024, y + swirl.y * reach / 1024,
                      radius * (swirl.z + 512) / 4096, paint.swirl, opacity);
    ui_circle_sub(x - radius / 3, y - radius * 3 / 8, radius / 4,
                  paint.shine, opacity * 7 / 8);
}

static struct rect marble_rect(const struct tray_view *view)
{
    struct place place = whole_screen();
    int reach = place.cell * MARBLE_RADIUS * 3 / 2 / 1000 + 2;
    int x = across(&place, view->marble.x) / PIXEL;
    int y = down(&place, view->marble.y) / PIXEL;

    return (struct rect){ x - reach, y - reach, 2 * reach + 1,
                          2 * reach + 1 };
}

/* ---- the screen ---- */

static struct rect status_strip(void)
{
    struct place place = whole_screen();

    return (struct rect){ place.x, 0, place.cell * TRAY_COLUMNS,
                          place.y - MARGIN + 1 };
}

static struct rect time_rect(void)
{
    struct rect strip = status_strip();

    return rect_cut_right(&strip, strip.w / 2);
}

void tray_begin(const struct tray_view *view)
{
    swirl.x = 300;
    swirl.y = -400;
    swirl.z = 890;
    rolled_to = view->marble;
    marble_was = marble_rect(view);
    time_was[0] = '\0';
}

void tray_redraw(const struct tray_view *view)
{
    static int sunk_was;
    struct rect now = marble_rect(view);

    if (rb->memcmp(&now, &marble_was, sizeof(now)) != 0 ||
        view->marble.speed_x != 0 || view->marble.speed_y != 0 ||
        view->sunk != sunk_was)
        redraw_moved(&marble_was, now);
    sunk_was = view->sunk;
    if (rb->strcmp(view->time, time_was) != 0) {
        rb->strlcpy(time_was, view->time, sizeof(time_was));
        ui_redraw_rect(time_rect());
    }
}

void tray_draw(const struct tray_view *view)
{
    struct place place = whole_screen();
    const struct tray_level *level = view->level;
    struct rect clip;
    char name[32];

    choose_paint();
    ui_fill((struct rect){ 0, 0, LCD_WIDTH, LCD_HEIGHT }, paint.rim);
    level_name(name, sizeof(name), view->number);
    ui_text(status_strip(), name, paint.text, UI_LEFT);
    ui_text(time_rect(), view->time, paint.text, UI_RIGHT);

    draw_wood(&place, TRAY_COLUMNS, TRAY_ROWS);
    clip = ui_clip((struct rect){ place.x, place.y,
                                  TRAY_COLUMNS * place.cell,
                                  TRAY_ROWS * place.cell });
    draw_goal(&place, level->goal);
    for (int i = 0; i < level->hole_count; i++)
        draw_hole(&place, hole_x(level, i), hole_y(level, i));
    draw_walls(&place, level, SHADOWS);
    if (view->sunk > 0)
        draw_marble(&place, view->marble.x, view->marble.y, view->sunk);
    draw_walls(&place, level, WALLS);
    if (view->sunk == 0)
        draw_marble(&place, view->marble.x, view->marble.y, 0);
    ui_clip_restore(clip);
}

/* A corner of a tray, seen from near */
void tray_picture(struct rect r)
{
    int cell = MAX(r.h / 3, 8), columns = r.w / cell;
    struct place place = {
        r.x + (r.w - columns * cell) / 2, r.y + (r.h - 3 * cell) / 2, cell,
    };
    struct rect clip = ui_clip(r);

    choose_paint();
    swirl.x = 500;
    swirl.y = 500;
    swirl.z = 720;
    draw_wood(&place, columns, 3);
    draw_goal(&place, columns - 1);
    draw_hole(&place, 2 * CELL + CELL / 2, 2 * CELL + CELL / 2);
    for (int part = SHADOWS; part <= WALLS; part++) {
        draw_wall(wall_rect(&place, columns - 1, 0, true), part);
        draw_wall(wall_rect(&place, 1, 2, false), part);
        draw_wall(wall_rect(&place, 1, 2, true), part);
    }
    draw_marble(&place, CELL * 3 / 2, CELL, 0);
    ui_clip_restore(clip);
}

void tray_points(struct rect r, int points)
{
    int radius = MAX(r.h / 6, 2);

    for (int i = 0; i < 3; i++) {
        int x = rect_mid_x(r) + (i - 1) * radius * 3;

        if (i < points)
            ui_circle(x, rect_mid_y(r), radius, ui_colors.accent);
        else
            ui_ring(x, rect_mid_y(r), radius, 1, ui_colors.text_dim);
    }
}
