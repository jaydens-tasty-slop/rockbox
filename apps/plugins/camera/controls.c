/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "controls.h"

static struct ui_anim snap;             /* percent of the inner circle */

void shutter_snap(void)
{
    ui_anim_start(&snap, 30, 100, HZ * 2 / 5, UI_EASE_BOUNCE);
}

static void draw_countdown(struct rect r, int left, int total)
{
    char digits[8];
    int radius = r.h / 2, width = MAX(radius / 7, 2);

    rb->snprintf(digits, sizeof(digits), "%d", (left + HZ - 1) / HZ);
    ui_ring(rect_mid_x(r), rect_mid_y(r), radius, width, ui_colors.outline);
    if (left > 0)
        ui_arc(rect_mid_x(r), rect_mid_y(r), radius, width, 0,
               360 * left / total, ui_colors.accent);
    ui_digits(rect_centered(r, r.w, r.h * 2 / 5), digits, ui_colors.text,
              UI_CENTER);
}

void shutter_draw(struct rect r, enum shutter_look look, int left, int total,
                  int id)
{
    int radius = r.h / 2, width = MAX(radius / 8, 2);
    int inner = radius - width - (UI_SMALL ? 1 : 3);
    int x = rect_mid_x(r), y = rect_mid_y(r);

    ui_target(r, id);
    if (look == SHUTTER_COUNTS) {
        draw_countdown(r, left, total);
        return;
    }
    if (ui_is_pressed(id))
        inner = inner * 85 / 100;
    if (ui_anim_running(&snap)) {
        inner = MIN(inner * ui_anim_value(&snap) / 100, radius - width);
        ui_animate(r);
    }
    if (look == SHUTTER_OFF) {
        ui_ring(x, y, radius, width, ui_colors.outline);
        ui_circle(x, y, inner, ui_colors.surface);
        return;
    }
    ui_ring(x, y, radius, width, ui_colors.text);
    if (look == SHUTTER_RECORDS)
        ui_fill_round(rect_centered(r, radius, radius), radius / 5,
                      ui_colors.negative);
    else
        ui_circle(x, y, inner, look == SHUTTER_PHOTO ? ui_colors.text
                                                     : ui_colors.negative);
}

static void draw_side_button(struct rect r, bool on, int id)
{
    int x = rect_mid_x(r), y = rect_mid_y(r);

    ui_target(r, id);
    ui_circle(x, y, r.h / 2, ui_is_pressed(id) ? ui_colors.surface_high
                                               : ui_colors.surface);
    ui_ring(x, y, r.h / 2, 2, on || ui_is_focused(id) ? ui_colors.accent
                                                      : ui_colors.outline);
}

void timer_button_draw(struct rect r, int seconds, int id)
{
    char digits[4];

    draw_side_button(r, seconds != 0, id);
    if (!seconds) {
        ui_icon(rect_centered(r, r.h / 2, r.h / 2), UI_ICON_CLOCK,
                ui_colors.text);
        return;
    }
    rb->snprintf(digits, sizeof(digits), "%d", seconds);
    ui_digits(rect_centered(r, r.w, r.h * 2 / 5), digits, ui_colors.accent,
              UI_CENTER);
}

void sound_button_draw(struct rect r, bool on, int id)
{
    static const struct ui_stroke microphone[] = {
        { 38, 18, 38, 48 }, { 62, 18, 62, 48 },         /* its body */
        { 38, 18, 50, 8 }, { 50, 8, 62, 18 },
        { 38, 48, 50, 58 }, { 50, 58, 62, 48 },
        { 22, 46, 28, 66 }, { 28, 66, 50, 76 },         /* its holder */
        { 50, 76, 72, 66 }, { 72, 66, 78, 46 },
        { 50, 76, 50, 94 }, { 34, 94, 66, 94 },         /* its foot */
    };
    static const struct ui_stroke crossed_out[] = { { 14, 8, 86, 92 } };
    struct rect icon = rect_centered(r, r.h * 11 / 20, r.h * 11 / 20);
    int thickness = UI_SMALL ? 1 : 2;

    draw_side_button(r, on, id);
    ui_strokes(icon, microphone, ARRAYLEN(microphone), thickness,
               on ? ui_colors.accent : ui_colors.text_dim);
    if (!on)
        ui_strokes(icon, crossed_out, ARRAYLEN(crossed_out), thickness + 1,
                   ui_colors.negative);
}
