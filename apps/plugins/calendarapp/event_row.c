/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "event_row.h"
#include "texts.h"

/* Apart from each other, and seen on light and on dark */
static const ui_color import_colors[] = {
    0xE08A2E, 0x35A06B, 0xB468D8, 0x2A9FB8, 0xD85C82, 0xA39030,
};

/* Past events are dim, also their colour */
static ui_color faded(ui_color color, bool is_past)
{
    return is_past ? ui_mix(color, ui_colors.background, 50) : color;
}

void source_colors_tell(void)
{
    ui_color colors[ARRAYLEN(import_colors) + 2];
    int count = ARRAYLEN(import_colors);

    rb->memcpy(colors, import_colors, sizeof(import_colors));
    for (int i = 0; i < 2; i++)
        colors[count++] = faded(import_colors[i], true);
    ui_use_colors(colors, count);
}

ui_color source_color(int source)
{
    if (source < SOURCE_IMPORTS)
        return ui_colors.accent;
    return import_colors[MIN(source - SOURCE_IMPORTS,
                             (int)ARRAYLEN(import_colors) - 1)];
}

int two_line_height(void)
{
    return 2 * ui_metrics.text + (UI_SMALL ? 3 : 2 * ui_metrics.gap);
}

void two_line_row(struct rect r, const char *title, const char *detail,
                  ui_color title_color)
{
    r = rect_centered(r, r.w, 2 * ui_metrics.text + (UI_SMALL ? 0 : 2));
    ui_text(rect_cut_top(&r, ui_metrics.text), title, title_color, UI_LEFT);
    ui_text(rect_cut_bottom(&r, ui_metrics.text), detail, ui_colors.text_dim,
            UI_LEFT);
}

static void draw_bar(struct rect *r, const struct occurrence *occurrence,
                     bool is_past)
{
    struct rect bar = rect_cut_left(r, UI_SMALL ? 2 : 4);
    int inset = UI_SMALL ? 2 : ui_metrics.gap / 2;

    ui_fill_round(rect_inset(bar, 0, inset), bar.w / 2,
                  faded(source_color(event_source(occurrence->event)),
                        is_past));
    rect_cut_left(r, ui_metrics.gap);
}

void event_row(struct rect r, const struct occurrence *occurrence)
{
    const struct event_text *text = event_text(occurrence->event);
    bool is_past = event_is_past(text, occurrence->day);
    char detail[DETAIL_TEXT];

    draw_bar(&r, occurrence, is_past);
    format_detail(detail, text, occurrence->day);
    two_line_row(r, event_title(text), detail,
                 is_past ? ui_colors.text_dim : ui_colors.text);
}

void event_line(struct rect r, const struct occurrence *occurrence)
{
    const struct event_text *text = event_text(occurrence->event);
    bool is_past = event_is_past(text, occurrence->day);
    char time[DATE_TEXT];

    draw_bar(&r, occurrence, is_past);
    if (text->start.minute != ALL_DAY)
        format_clock_time(time, text->start.minute);
    else
        format_years(time, text, occurrence->day);
    if (time[0]) {
        /* times in a column at the left, years after the title */
        bool is_time = text->start.minute != ALL_DAY;
        int width = ui_text_width(time);
        struct rect part = is_time ? rect_cut_left(&r, width)
                                   : rect_cut_right(&r, width);
        ui_text(part, time, ui_colors.text_dim, UI_LEFT);
        if (is_time)
            rect_cut_left(&r, ui_metrics.gap);
        else
            rect_cut_right(&r, ui_metrics.gap);
    }
    ui_text(r, event_title(text),
            is_past ? ui_colors.text_dim : ui_colors.text, UI_LEFT);
}

void value_row(struct rect r, const char *name, const char *value, int id)
{
    ui_target(r, id);
    ui_row_background(r, id);
    ui_list_row(rect_inset(r, ui_metrics.gap, 0), UI_ICON_NONE, name, value);
}
