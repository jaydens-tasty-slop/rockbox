/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Sand Picture: coloured sand between two panes of glass. It runs to where
 * the player is tilted, and a shake mixes it. sand.c moves it. */
#define TEXTS_FOR_sandpicture
#include "sand.h"
#include "lib/appearance.h"
#include "lib/tilt/angle.h"
#include "lib/tilt/saved.h"
#include "../common/shell.h"
#include "plugintexts/tilt_english.h"

#define SAVED_FILE    "sandpicture.dat"
#define SAVED_VERSION 1

static struct { int32_t scene; } saved;

static struct sand sand;

/* ---- drawing ---- */

#define COLORS (1 + SAND_COLORS * SAND_SHADES)
static struct { ui_color cell[COLORS], solid, solid_edge, frame; } paint;

static void choose_paint(void)
{
    static const ui_color grains[2][SAND_COLORS] = {
        { 0xE4572E, 0xF2A541, 0x2E9C8F, 0x35589A },     /* light */
        { 0xFF7F6B, 0xFFD27A, 0x5FD6C2, 0x8C8CF5 },     /* dark */
    };
    bool dark = appearance_dark();

    paint.cell[SAND_EMPTY] = dark ? 0x121A2E : 0xFBF3E4;
    for (int i = 0; i < SAND_COLORS * SAND_SHADES; i++)
        paint.cell[1 + i] = ui_mix(grains[dark][i / SAND_SHADES],
                                   dark ? 0x000000 : 0xFFFFFF,
                                   i % SAND_SHADES * 18);
    paint.solid      = dark ? 0x57688F : 0x8C6A4E;
    paint.solid_edge = dark ? 0x7F93C2 : 0xB08C6B;
    paint.frame      = dark ? 0x2A3450 : 0x6B4A33;
}

static struct rect glass(int cell)
{
    struct rect screen = { 0, 0, LCD_WIDTH, LCD_HEIGHT };

    return rect_centered(screen, SAND_COLUMNS * cell, SAND_ROWS * cell);
}

#define CELL_PIXELS MIN(LCD_WIDTH / SAND_COLUMNS, LCD_HEIGHT / SAND_ROWS)

static ui_color cell_color(int x, int y)
{
    uint8_t cell = sand.cells[y][x];

    if (cell != SAND_SOLID)
        return paint.cell[cell];
    /* light falls on what has nothing above it */
    return y > 0 && sand.cells[y - 1][x] != SAND_SOLID ? paint.solid_edge
                                                       : paint.solid;
}

/* Cells of one colour side by side are one rectangle */
static void draw_row(struct rect area, int cell, int y)
{
    int start = 0;
    ui_color color = cell_color(0, y);

    for (int x = 1; x <= SAND_COLUMNS; x++) {
        ui_color next = x < SAND_COLUMNS ? cell_color(x, y) : ~0u;

        if (next == color)
            continue;
        ui_fill((struct rect){ area.x + start * cell, area.y + y * cell,
                               (x - start) * cell, cell }, color);
        start = x;
        color = next;
    }
}

static void draw_sand(struct rect area, int cell)
{
    for (int y = 0; y < SAND_ROWS; y++)
        if (ui_visible((struct rect){ area.x, area.y + y * cell, area.w,
                                      cell }))
            draw_row(area, cell, y);
}

static void draw(void)
{
    choose_paint();
    ui_fill((struct rect){ 0, 0, LCD_WIDTH, LCD_HEIGHT }, paint.frame);
    draw_sand(glass(CELL_PIXELS), CELL_PIXELS);
}

static void redraw(void)
{
    struct rect area = glass(CELL_PIXELS);
    int left = sand.changed.left, top = sand.changed.top;

    if (sand.changed.right < left)
        return;
    ui_redraw_rect((struct rect){
        area.x + left * CELL_PIXELS, area.y + top * CELL_PIXELS,
        (sand.changed.right + 1 - left) * CELL_PIXELS,
        (sand.changed.bottom + 1 - top) * CELL_PIXELS,
    });
    sand_drawn(&sand);
}

/* ---- playing ---- */

static void begin(void)
{
    sand_begin(&sand, saved.scene, *rb->current_tick);
}

static void step(void)
{
    struct lean gravity = tilt_gravity();

    if (tilt_was_shaken()) {
        ui_log("shaken");
        sand_shake(&sand);
    }
    sand_step(&sand, gravity.x, gravity.y);
}

/* The scene as it will be: its upper part, sand and all. Always the same
 * sand, as only a part of the screen may be drawn again. */
static void picture(struct rect r)
{
    struct rect clip = ui_clip(r);
    int cell = MAX(r.w / SAND_COLUMNS, 1);

    sand_begin(&sand, saved.scene, 1);
    for (int i = 0; i < 45; i++)
        sand_step(&sand, 350, 940);
    choose_paint();
    ui_fill(r, paint.frame);
    draw_sand((struct rect){ r.x + (r.w - SAND_COLUMNS * cell) / 2,
                             r.y + (r.h - SAND_ROWS * cell) / 2,
                             SAND_COLUMNS * cell, SAND_ROWS * cell }, cell);
    ui_clip_restore(clip);
}

static const char *scene_name(void)
{
    static const ui_text_id names[SCENE_COUNT] = {
        [SCENE_FRAME] = TILT_SAND_FRAME,
        [SCENE_HOURGLASS] = TILT_SAND_HOURGLASS,
        [SCENE_SHELVES] = TILT_SAND_SHELVES, [SCENE_PEGS] = TILT_SAND_PEGS,
    };

    return ui_tr(names[saved.scene]);
}

static void change_scene(void)
{
    saved.scene = (saved.scene + 1) % SCENE_COUNT;
}

static void save(void)
{
    saved_write(SAVED_FILE, SAVED_VERSION, &saved, sizeof(saved));
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct shell_app sand_picture = {
        .name = "Sand Picture",
        .title = TILT_SAND_NAME, .how = TILT_SAND_HOW,
        .help = TILT_SAND_HELP, .about = TILT_SAND_ABOUT,
        .picture = picture, .option = scene_name,
        .change_option = change_scene,
        .begin = begin, .step = step, .redraw = redraw, .draw = draw,
        .save = save, .is_toy = true,
    };

    (void)parameter;
    if (saved_read(SAVED_FILE, SAVED_VERSION, &saved, sizeof(saved)) &&
        (saved.scene < 0 || saved.scene >= SCENE_COUNT))
        saved.scene = SCENE_FRAME;
    return shell_run(&sand_picture);
}
