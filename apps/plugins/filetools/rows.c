/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "rows.h"

int two_line_row_height(void)
{
    return MAX(2 * ui_metrics.text + ui_metrics.gap, UI_TOUCH ?
               ui_metrics.target : 0);
}

int wrapped_height(int width, const char *text, int max_lines)
{
    return MIN(ui_text_wrapped_height(width, text),
               max_lines * ui_text_wrapped_height(width, "1"));
}

static void draw_icon_in_front(struct rect *r, enum ui_icon icon)
{
    struct rect place = rect_cut_left(r, ui_metrics.icon);

    rect_cut_left(r, ui_metrics.gap);
    ui_icon(rect_centered(place, ui_metrics.icon, ui_metrics.icon), icon,
            ui_colors.text_dim);
}

void draw_name_row(struct rect r, enum ui_icon icon, const char *name,
                   const char *detail)
{
    draw_icon_in_front(&r, icon);
    r = rect_centered(r, r.w, 2 * ui_metrics.text);
    ui_text(rect_cut_top(&r, ui_metrics.text), name, ui_colors.text, UI_LEFT);
    ui_text(r, detail, ui_colors.text_dim, UI_LEFT);
}

void draw_fact_row(struct rect r, const char *label, const char *value,
                   bool opens)
{
    if (opens) {
        int size = ui_metrics.text * 3 / 4;

        ui_icon(rect_centered(rect_cut_right(&r, size), size, size),
                UI_ICON_FORWARD, ui_colors.text_dim);
        rect_cut_right(&r, ui_metrics.gap);
    }
    r = rect_centered(r, r.w, 2 * ui_metrics.text);
    ui_text(rect_cut_top(&r, ui_metrics.text), label, ui_colors.text_dim,
            UI_LEFT);
    ui_text(r, value, ui_colors.text, UI_LEFT);
}

static void draw_bar(struct rect r, int permille)
{
    int radius = r.h / 2;

    ui_fill_round(r, radius, ui_colors.outline);
    if (permille > 0) {
        r.w = MAX(r.w * MIN(permille, 1000) / 1000, r.h);
        ui_fill_round(r, radius, ui_colors.accent);
    }
}

void draw_amount_row(struct rect r, enum ui_icon icon, const char *name,
                     const char *amount, int permille)
{
    int bar = busy_strip_height();
    struct rect line;

    if (ui_has_large_font()) {          /* the amount under the name */
        r = rect_centered(r, r.w, 2 * ui_metrics.text + bar);
        ui_text(rect_cut_top(&r, ui_metrics.text), name, ui_colors.text,
                UI_LEFT);
        ui_text(rect_cut_top(&r, ui_metrics.text), amount,
                ui_colors.text_dim, UI_RIGHT);
        draw_bar(r, permille);
        return;
    }
    draw_icon_in_front(&r, icon);
    r = rect_centered(r, r.w, ui_metrics.text + ui_metrics.gap / 2 + bar);
    line = rect_cut_top(&r, ui_metrics.text);
    ui_text(rect_cut_right(&line, ui_text_width(amount)), amount,
            ui_colors.text_dim, UI_RIGHT);
    rect_cut_right(&line, ui_metrics.gap);
    ui_text(line, name, ui_colors.text, UI_LEFT);
    draw_bar(rect_cut_bottom(&r, bar), permille);
}

void draw_large_amount(struct rect r, const char *digits, const char *unit)
{
    int unit_width = ui_text_width(unit) + ui_metrics.gap;
    char text[48];

    rect_cut_top(&r, ui_metrics.gap);   /* away from the title */
    int height = ui_digits_fit(r.w - unit_width, r.h, digits);
    if (height < ui_metrics.text || ui_is_read()) {     /* as one text */
        rb->snprintf(text, sizeof(text), "%s %s", digits, unit);
        ui_text(r, text, ui_colors.text, UI_LEFT);
        return;
    }
    r = rect_centered(r, r.w, height);
    ui_digits(rect_cut_left(&r, ui_digits_width(height, digits)), digits,
              ui_colors.text, UI_LEFT);
    rect_cut_left(&r, ui_metrics.gap);
    /* on the line that the digits stand on */
    ui_text((struct rect){ r.x, rect_bottom(r) - ui_metrics.text * 4 / 5,
                           r.w, ui_metrics.text },
            unit, ui_colors.text_dim, UI_LEFT);
}

int verdict_size(void)
{
    return MAX(ui_metrics.target, 2 * ui_metrics.text + ui_metrics.gap);
}

void draw_verdict(struct rect r, enum ui_icon icon, ui_color color)
{
    int radius = MIN(r.w, r.h) / 2;

    ui_circle(rect_mid_x(r), rect_mid_y(r), radius, color);
    ui_icon(rect_centered(r, radius, radius), icon, ui_colors.on_accent);
}

enum ui_icon icon_of_kind(enum file_kind kind)
{
    static const uint8_t icons[KIND_COUNT] = {
        [KIND_FOLDER] = UI_ICON_FOLDER, [KIND_MUSIC] = UI_ICON_NOTE,
        [KIND_PLAYLIST] = UI_ICON_PLAY, [KIND_PICTURE] = UI_ICON_LIGHT,
        [KIND_TEXT] = UI_ICON_EDIT, [KIND_VIDEO] = UI_ICON_RECORD,
        [KIND_CHECKSUMS] = UI_ICON_CHECK, [KIND_OTHER] = UI_ICON_FILE,
    };

    return icons[kind];
}

/* ---- long work ---- */

int busy_strip_height(void)
{
    return UI_SMALL ? 3 : 5;
}

/* 0..1000 and back within three seconds */
static int to_and_fro(void)
{
    int phase = ui_now() % (3 * HZ) * 2000 / (3 * HZ);

    return phase < 1000 ? phase : 2000 - phase;
}

void draw_busy_strip(struct rect r, int permille)
{
    if (permille >= 0) {
        draw_bar(r, permille);
        return;
    }
    int length = r.w / 4;

    draw_bar(r, 0);
    r.x += (r.w - length) * to_and_fro() / 1000;
    r.w = length;
    ui_fill_round(r, r.h / 2, ui_colors.accent);
}
