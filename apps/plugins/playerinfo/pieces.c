/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "pages.h"

/* "%" stays after its number in every language */
static void draw_digits_and_unit(struct rect block, int digits_width,
                                 int space, const char *digits,
                                 const char *unit, ui_color color)
{
    bool mirrored = ui_mirrored;

    if (rb->strcmp(unit, "%") == 0)
        ui_mirror_pause();
    struct rect number = rect_cut_left(&block, digits_width);
    rect_cut_left(&block, space);
    ui_digits(number, digits, color, UI_LEFT);
    /* the unit stands on the same line as the digits */
    int descent = ui_metrics.text / 5;
    ui_text((struct rect){ block.x,
                           rect_bottom(block) - ui_metrics.text + descent,
                           block.w, ui_metrics.text },
            unit, ui_colors.text_dim, UI_LEFT);
    ui_mirror_resume(mirrored);
}

/* With a large font on a small screen: all of it as text */
static void draw_value_as_text(struct rect r, const char *digits,
                               const char *unit, ui_color color,
                               enum ui_align align)
{
    char text[40];

    rb->snprintf(text, sizeof(text), "%s %s", digits, unit);
    ui_text(rect_centered(r, r.w, ui_metrics.text), text, color, align);
}

void draw_value(struct rect r, const char *digits, const char *unit,
                ui_color color, enum ui_align align)
{
    if (!digits) {
        ui_text(r, unit, color, align);
        return;
    }

    int space = ui_metrics.gap / 2 + 1, unit_width = ui_text_width(unit);
    int height = ui_digits_fit(r.w - space - unit_width, r.h, digits);

    /* smaller than the text they would be hard to read */
    if (height < ui_metrics.text * 2 / 3 || ui_is_read()) {
        draw_value_as_text(r, digits, unit, color, align);
        return;
    }
    int digits_width = ui_digits_width(height, digits);
    int width = digits_width + space + unit_width;

    r = rect_centered(r, r.w, height);
    if (align == UI_LEFT)
        r = rect_cut_left(&r, width);
    else if (align == UI_RIGHT)
        r = rect_cut_right(&r, width);
    else
        r = rect_centered(r, width, height);
    draw_digits_and_unit(r, digits_width, space, digits, unit, color);
}

/* ---- the battery ---- */

ui_color battery_color(const struct battery_reading *reading)
{
    if (battery_is_low(reading))
        return ui_colors.negative;
    return reading->state == BATTERY_IN_USE ? ui_colors.accent
                                            : ui_colors.positive;
}

void draw_battery(struct rect r, int percent, ui_color color)
{
    int wall = UI_SMALL ? 1 : 2, radius = MAX(r.h / 6, 2);
    bool mirrored = ui_mirror_pause();  /* it fills from the left */
    struct rect knob = rect_cut_right(&r, MAX(r.w / 16, 2));

    ui_fill_round(rect_centered(knob, knob.w, r.h * 2 / 5), knob.w / 2,
                  ui_colors.text_dim);
    ui_outline_round(r, radius, wall, ui_colors.text_dim);
    r = rect_inset(r, 2 * wall, 2 * wall);
    if (percent > 0) {
        r.w = MAX(r.w * MIN(percent, 100) / 100, 2);
        ui_fill_round(r, ui_clamp(radius - 2 * wall, 0, r.w / 2), color);
    }
    ui_mirror_resume(mirrored);
}

/* ---- rows ---- */

static int bar_height(void)
{
    return UI_SMALL ? 3 : 6;
}

int bar_row_height(void)
{
    return ui_metrics.text + bar_height() + ui_metrics.gap * 5 / 2;
}

void draw_bar_row(struct rect r, const struct bar_row *row)
{
    int content = ui_metrics.text + ui_metrics.gap / 2 + bar_height();

    r = rect_centered(r, r.w, content);
    ui_list_row(rect_cut_top(&r, ui_metrics.text), UI_ICON_NONE, row->label,
                row->value_text);
    chart_bar(rect_cut_bottom(&r, bar_height()), row->value, row->max,
              row->color);
}

int fact_row_height(void)
{
    return 2 * ui_metrics.text + ui_metrics.gap;
}

void draw_fact_row(struct rect r, const char *label, const char *value)
{
    r = rect_centered(r, r.w, 2 * ui_metrics.text);
    ui_text(rect_cut_top(&r, ui_metrics.text), label, ui_colors.text_dim,
            UI_LEFT);
    ui_text(r, value, ui_colors.text, UI_LEFT);
}
