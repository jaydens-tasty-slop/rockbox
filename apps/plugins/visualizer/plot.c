/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "plot.h"
#include "level.h"
#include "options.h"
#include "spectrum.h"

int plot_height(struct rect area, int position)
{
    return UI_SUBPIXELS(rect_bottom(area)) -
           UI_SUBPIXELS(area.h) * position / FULL_POSITION;
}

/* A row that is covered in part */
static void part_of_row(int x, int y, int width, int sixteenths,
                        ui_color color)
{
    ui_fill_alpha((struct rect){ x, y, width, 1 }, color,
                  sixteenths * 255 / 16);
}

void plot_bar(int x, int width, int top, int bottom, ui_color color)
{
    int first = top / 16, last = bottom / 16;

    if (top >= bottom)
        return;
    if (first == last) {
        part_of_row(x, first, width, bottom - top, color);
        return;
    }
    part_of_row(x, first, width, 16 - top % 16, color);
    ui_fill((struct rect){ x, first + 1, width, last - first - 1 }, color);
    part_of_row(x, last, width, bottom % 16, color);
}

struct rect plot_rows(struct rect area, int top, int bottom)
{
    int first = top / 16 - 1, last = bottom / 16 + 1;

    return rect_intersection(area, (struct rect){ area.x, first, area.w,
                                                  last - first + 1 });
}

/* ---- scales ---- */

int plot_gutter(void)
{
    /* the widest labels, and room between them and the plot */
    return MAX(ui_text_width("-40"), ui_text_width("100")) + 5;
}

/* Tenths of a decibel from mark to mark; a large font needs more */
static int scale_spacing(struct rect area)
{
    struct scale_mark first, second;

    if (UI_SMALL)
        return 200;
    scale_mark(0, 100, &first);
    scale_mark(1, 100, &second);
    return UI_TIGHT && (plot_height(area, second.position) -
                         plot_height(area, first.position)) / 16 <
                        ui_metrics.text ? 200 : 100;
}

void plot_scale(struct rect area, struct rect gutter)
{
    int spacing = scale_spacing(area);
    struct scale_mark mark;
    ui_color line = ui_mix(ui_colors.background, ui_colors.outline, 70);

    for (int i = 0; scale_mark(i, spacing, &mark); i++) {
        int y = plot_height(area, mark.position) / 16;
        struct rect label = { gutter.x, y - ui_metrics.text / 2,
                              gutter.w - 3, ui_metrics.text };

        ui_fill((struct rect){ area.x, MIN(y, rect_bottom(area) - 1), area.w,
                               1 }, line);
        label.y = MAX(label.y, area.y);
        label.y = MIN(label.y, rect_bottom(area) - label.h);
        ui_text(label, mark.label, ui_colors.text_dim, UI_RIGHT);
    }
}

static const struct { int hertz; const char *label; } frequency_marks[] = {
    { 100, "100" }, { 1000, "1k" }, { 5000, "5k" }, { 10000, "10k" },
    { 15000, "15k" },
};

/* The round ones on a scale by octaves, evenly spaced ones on a linear one */
static bool mark_is_used(int index)
{
    bool by_octaves = options.values[OPTION_FREQUENCIES] ==
                      FREQUENCIES_LOGARITHMIC;
    int hertz = frequency_marks[index].hertz;

    return by_octaves ? hertz == 100 || hertz == 1000 || hertz == 10000
                      : hertz >= 5000;
}

void plot_frequencies_across(struct rect area, struct rect labels)
{
    for (int i = 0; i < (int)ARRAYLEN(frequency_marks); i++) {
        if (!mark_is_used(i))
            continue;
        int x = area.x + spectrum_position(frequency_marks[i].hertz) *
                area.w / FULL_POSITION;
        int width = ui_text_width(frequency_marks[i].label);
        ui_fill((struct rect){ x, area.y, 1, area.h },
                ui_mix(ui_colors.background, ui_colors.outline, 70));
        ui_text((struct rect){ x - width / 2, labels.y, width, labels.h },
                frequency_marks[i].label, ui_colors.text_dim, UI_CENTER);
    }
}

void plot_frequencies_up(struct rect area, struct rect labels)
{
    for (int i = 0; i < (int)ARRAYLEN(frequency_marks); i++) {
        if (!mark_is_used(i))
            continue;
        int y = plot_height(area,
                            spectrum_position(frequency_marks[i].hertz)) / 16;
        ui_fill((struct rect){ rect_right(labels) - 3, y, 3, 1 },
                ui_colors.outline);
        ui_text((struct rect){ labels.x, y - ui_metrics.text / 2,
                               labels.w - 4, ui_metrics.text },
                frequency_marks[i].label, ui_colors.text_dim, UI_RIGHT);
    }
}

/* ---- */

struct rect plot_readout_rect(struct rect area)
{
    struct rect line = rect_cut_top(&area, ui_metrics.text);

    return rect_cut_right(&line, line.w * 3 / 4);
}

void plot_readout(struct rect area, const char *text)
{
    ui_text(plot_readout_rect(area), text, ui_colors.text_dim, UI_RIGHT);
}

void plot_join(struct rect *joined, struct rect r)
{
    if (rect_is_empty(r))
        return;
    *joined = rect_is_empty(*joined) ? r : rect_union(*joined, r);
}
