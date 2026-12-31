/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "big_time.h"

int big_time_height(struct rect r, const char *text)
{
    return ui_digits_fit(r.w, r.h, text);
}

static struct rect digits_area(struct rect r, const char *text)
{
    return rect_centered(r, r.w, big_time_height(r, text));
}

void big_time_draw(struct rect r, const char *text, ui_color color,
                   enum ui_align align)
{
    ui_digits(digits_area(r, text), text, color, align);
}

void big_time_redraw(struct rect r, const char *before, const char *now,
                     enum ui_align align)
{
    if (big_time_height(r, before) != big_time_height(r, now))
        ui_redraw_rect(r);
    else
        ui_redraw_digits(digits_area(r, now), before, now, align);
}
