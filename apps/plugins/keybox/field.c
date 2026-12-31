/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "field.h"
#include "vault.h"
#include "crypt.h"

int count_characters(const char *text)
{
    int count = 0;

    for (; *text; text++)
        count += !ui_utf8_is_inside(text);
    return count;
}

void draw_title(struct rect *area, const char *title, const char *shorter)
{
    /* Back is beside it, and by touch the menu's button */
    int beside = UI_TOUCH ? 2 * (ui_metrics.target + ui_metrics.gap)
                          : ui_metrics.icon + ui_metrics.gap;

    ui_header(area, ui_line_that_fits(area->w - beside, title, shorter), true);
}

void draw_button(struct rect r, const char *label, const char *shorter,
                 enum ui_button_style style, int id)
{
    ui_button(r, ui_line_that_fits(r.w - 2 * ui_metrics.gap, label, shorter),
              style, id);
}

void draw_dots(struct rect r, int count, ui_color color)
{
    int radius = MAX(ui_metrics.text / 6, 2), step = radius * 3;

    if (count * step > r.w)
        step = r.w / count;
    for (int i = 0; i < count; i++)
        ui_circle(rect_cut_left(&r, step).x + radius, rect_mid_y(r), radius,
                  color);
}

/* So many bytes of the text fit in the width */
static int bytes_that_fit(const char *text, int width)
{
    char line[FIELD_SIZE];
    int fitting = 0;

    for (int end = 1; end < FIELD_SIZE; end++) {
        rb->strlcpy(line, text, end + 1);
        if (!ui_utf8_is_inside(text + end)) {
            if (ui_text_width(line) > width)
                break;
            fitting = end;
        }
        if (!text[end])
            break;
    }
    wipe(line, sizeof(line));
    return MAX(fitting, 1);
}

int draw_long_text(struct rect r, const char *text, ui_color color)
{
    int top = r.y;
    char line[FIELD_SIZE];

    if (ui_is_read()) {
        ui_text(r, text, color, UI_LEFT);
        return ui_metrics.text;
    }
    while (*text) {
        int length = bytes_that_fit(text, r.w);

        rb->strlcpy(line, text, length + 1);
        ui_text(rect_cut_top(&r, ui_metrics.text), line, color, UI_LEFT);
        text += length;
    }
    wipe(line, sizeof(line));
    return r.y - top;
}
