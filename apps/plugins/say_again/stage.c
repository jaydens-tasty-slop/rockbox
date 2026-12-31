/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What is around the character: a warm round light, the rug it stands on,
 * and what floats over its head when it sleeps or dances. */
#include "say_again.h"
#include "obbo.h"
#include "patch.h"

/* The widest it gets, and how much of the stage is below its feet */
#define STAGE_WIDTH     1900
#define STAGE_HEIGHT    (OBBO_HEIGHT + 380)
#define FLOOR_HEIGHT    250

#define ROUND_POINTS    32

static bool asleep, dancing;

void stage_set_camera(struct rect stage)
{
    int pixels = MIN(stage.w * 1000 / STAGE_WIDTH,
                     stage.h * 1000 / STAGE_HEIGHT);

    camera_set((struct spot){
        rect_mid_x(stage) * 16,
        rect_bottom(stage) * 16 - FLOOR_HEIGHT * pixels * 16 / 1000,
    }, pixels);
}

/* An oval, its middle and halves in units */
static void draw_oval(int height, int half_width, int half_height,
                      ui_color color)
{
    struct spot points[ROUND_POINTS];
    struct spot middle = camera_spot((struct vector){ 0, height, 0 });

    for (int i = 0; i < ROUND_POINTS; i++) {
        int angle = DEGREES(360) / ROUND_POINTS * i;
        points[i] = (struct spot){
            middle.x + camera_length(half_width) * sine(angle) / UNIT_LENGTH,
            middle.y + camera_length(half_height) * cosine(angle) /
                       UNIT_LENGTH,
        };
    }
    patch_fill(points, ROUND_POINTS, color, 255);
}

ui_color stage_color(enum stage_part part)
{
    static const unsigned char percent[] = { 11, 38, 26 };

    return ui_mix(ui_colors.background, ui_colors.accent, percent[part]);
}

void stage_draw(struct rect stage)
{
    struct rect clip = ui_clip(stage);

    draw_oval(930, 1010, 1010, stage_color(STAGE_WALL));
    draw_oval(-10, 1130, 220, stage_color(STAGE_RIM));
    draw_oval(10, 1000, 175, stage_color(STAGE_FLOOR));
    ui_clip_restore(clip);
}

/* ---- what floats ---- */

#define FLOATING        3
#define FLOAT_TIME      (3 * HZ)        /* from its head to where it fades */

void stage_set_effects(bool is_asleep, bool is_dancing)
{
    asleep = is_asleep;
    dancing = is_dancing;
}

/* Up from its crown, to the right when it sleeps and to both sides when it
 * dances */
static struct rect effects_area(void)
{
    struct spot crown = obbo_crown();
    int size = camera_length(900) / 16, up = crown.y - size * 3 / 4;

    if (asleep)
        return (struct rect){ crown.x + size / 8, up, size, size };
    return (struct rect){ crown.x - size, up, 2 * size, size };
}

struct rect stage_effects_bounds(void)
{
    if (!asleep && !dancing)
        return (struct rect){ 0, 0, 0, 0 };
    return effects_area();
}

/* It grows, rises and fades; `age` is 0..FLOAT_TIME */
static void draw_floating(struct rect area, int index, int age)
{
    int side = asleep || index % 2 ? 1 : -1;
    int size = ui_metrics.text * (FLOAT_TIME + age) / (2 * FLOAT_TIME);
    int sway = area.h / 14 * sine(DEGREES(360) * age / FLOAT_TIME) /
               UNIT_LENGTH;
    int out = asleep ? area.w * age / FLOAT_TIME * 2 / 3
                     : area.w / 3 + area.w / 9 * age / FLOAT_TIME;
    int x = (asleep ? area.x : rect_mid_x(area)) + side * out + sway;
    int y = rect_bottom(area) - size - (area.h - size) * age / FLOAT_TIME;
    ui_color color = ui_mix(ui_colors.text, ui_colors.background,
                            age * 80 / FLOAT_TIME);
    static const struct ui_stroke sleep_letter[] = {
        { 15, 15, 85, 15 }, { 85, 15, 15, 85 }, { 15, 85, 85, 85 },
    };
    struct rect box = { x, y, size, size };

    if (asleep)
        ui_strokes(rect_centered(box, size * 3 / 5, size * 3 / 5),
                   sleep_letter, ARRAYLEN(sleep_letter), UI_SMALL ? 1 : 2,
                   color);
    else
        ui_icon(box, UI_ICON_NOTE, color);
}

void stage_draw_effects(void)
{
    if (!asleep && !dancing)
        return;
    for (int i = 0; i < FLOATING; i++)
        draw_floating(effects_area(), i,
                      (ui_now() + i * FLOAT_TIME / FLOATING) % FLOAT_TIME);
}
