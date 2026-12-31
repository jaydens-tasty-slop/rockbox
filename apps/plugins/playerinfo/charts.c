/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "charts.h"
#include "lib/appearance.h"
#include "lib/ui/ui_mirror.h"

/* ---- colours ---- */

static const ui_color dark_colors[CHART_COLOR_COUNT] = {
    0x3987E5, 0xD95926, 0x199E70, 0xC98500, 0x9085E9, 0xD55181,
};
static const ui_color light_colors[CHART_COLOR_COUNT] = {
    0x2A6FC4, 0xC8541F, 0x12895F, 0xA87200, 0x6A55C8, 0xC24480,
};
static const ui_color *colors = light_colors;

/* Not in chart_color(): appearance_dark() reads a file */
void chart_colors_load(void)
{
    colors = appearance_dark() ? dark_colors : light_colors;
    ui_use_colors(colors, CHART_COLOR_COUNT);
}

ui_color chart_color(int index)
{
    return colors[index % CHART_COLOR_COUNT];
}

void chart_swatch(struct rect r, int index)
{
    int size = MIN(ui_metrics.text * 2 / 3, r.w);

    ui_fill_round(rect_centered(r, size, size), size / 4, chart_color(index));
}

/* ---- bars ---- */

static uint64_t sum(const uint64_t *values, int count)
{
    uint64_t total = 0;

    for (int i = 0; i < count; i++)
        total += values[i];
    return total;
}

void chart_parts(struct rect r, const uint64_t *values, int count,
                 uint64_t total)
{
    const int gap = UI_SMALL ? 1 : 2, sliver = 2;

    if (total == 0)
        total = sum(values, count);
    ui_fill(r, ui_colors.outline);
    if (total == 0)
        return;
    bool mirrored = ui_mirror_pause();
    for (int i = 0; i < count && r.w > 0; i++) {
        int width = r.w;

        if (values[i] == 0)
            continue;
        /* what is left of the bar for what is left of the total: the
         * slivers then come off the large parts */
        if (values[i] < total)
            width = MAX((int)(r.w * values[i] / total), sliver + gap);
        total -= MIN(values[i], total);

        struct rect part = rect_cut_left(&r, width);
        struct rect space = rect_cut_right(&part, gap);
        ui_fill(space, ui_colors.background);
        ui_fill(part, chart_color(i));
    }
    ui_mirror_resume(mirrored);
}

void chart_bar(struct rect r, uint64_t value, uint64_t max, ui_color color)
{
    if (max == 0 || value == 0)
        return;
    r.w = MAX((int)(r.w * MIN(value, max) / max), r.h);
    ui_fill_round(r, r.h / 2, color);
}

/* ---- a line ---- */

void chart_series_clear(struct chart_series *series)
{
    series->count = series->added = 0;
    series->keep_every = 1;
}

static void drop_every_second(struct chart_series *series)
{
    series->count /= 2;
    for (int i = 0; i < series->count; i++)
        series->points[i] = series->points[2 * i];
    series->keep_every *= 2;
}

void chart_series_add(struct chart_series *series, int x, int y)
{
    if (series->added++ % series->keep_every != 0)
        return;
    if (series->count == CHART_MAX_POINTS)
        drop_every_second(series);
    series->points[series->count++] = (struct chart_point){ x, y };
}

void chart_series_range(const struct chart_series *series, int *min, int *max)
{
    *min = INT_MAX;
    *max = INT_MIN;
    for (int i = 0; i < series->count; i++) {
        *min = MIN(*min, series->points[i].y);
        *max = MAX(*max, series->points[i].y);
    }
}

/* Where a point is on the screen */
static struct chart_point place(struct rect plot,
                                const struct chart_line *line, int index)
{
    const struct chart_series *series = line->series;
    struct chart_point point = series->points[index];
    int first_x = series->points[0].x;
    int width = MAX(series->points[series->count - 1].x - first_x, 1);
    int height = MAX(line->max - line->min, 1);
    int above = ui_clamp(point.y, line->min, line->max) - line->min;

    return (struct chart_point){
        plot.x + (int)((int64_t)(point.x - first_x) * (plot.w - 1) / width),
        plot.y + plot.h - 1 - (int)((int64_t)above * (plot.h - 1) / height),
    };
}

/* The space under the line from one point to the next, tinted */
static void fill_under(struct rect plot, struct chart_point from,
                       struct chart_point to, ui_color color)
{
    int width = MAX(to.x - from.x, 1);

    for (int x = from.x; x < to.x; x++) {
        int y = from.y + (to.y - from.y) * (x - from.x) / width;
        ui_fill_alpha((struct rect){ x, y, 1, rect_bottom(plot) - y }, color,
                      45);
    }
}

static void draw_grid(struct rect plot)
{
    const int lines = 3;

    for (int i = 0; i < lines; i++)
        ui_fill((struct rect){ plot.x, plot.y + (plot.h - 1) * i / (lines - 1),
                               plot.w, 1 }, ui_colors.outline);
}

/* The y labels stand beside the ends of the axis, the x labels under it */
static struct rect draw_labels(struct rect r, const struct chart_line *line)
{
    int width = MAX(ui_text_width(line->min_label),
                    ui_text_width(line->max_label));
    int height = ui_metrics.text;
    struct rect x_labels = rect_cut_bottom(&r, height + 2);
    struct rect y_labels = rect_cut_left(&r, width);

    rect_cut_left(&r, ui_metrics.gap);
    x_labels = rect_intersection(x_labels, (struct rect){ r.x, x_labels.y,
                                                    r.w, x_labels.h });
    ui_text(x_labels, line->start_label, ui_colors.text_dim, UI_LEFT);
    rect_cut_left(&x_labels, ui_text_width(line->start_label) +
                             ui_metrics.gap);
    if (x_labels.w >= ui_text_width(line->end_label))
        ui_text(x_labels, line->end_label, ui_colors.text_dim, UI_RIGHT);
    ui_text(rect_cut_top(&y_labels, height), line->max_label,
            ui_colors.text_dim, UI_RIGHT);
    ui_text(rect_cut_bottom(&y_labels, height), line->min_label,
            ui_colors.text_dim, UI_RIGHT);
    /* the top and bottom lines are level with the middle of the labels */
    return rect_inset(r, 0, height / 2);
}

static void draw_line_chart(struct rect r, const struct chart_line *line)
{
    const int thickness = UI_SMALL ? 1 : 2, end_radius = UI_SMALL ? 2 : 4;
    struct rect plot = draw_labels(r, line);

    rect_cut_right(&plot, end_radius);
    if (rect_is_empty(plot) || line->series->count < 2 || !ui_visible(r))
        return;
    draw_grid(plot);

    struct chart_point from = place(plot, line, 0);
    for (int i = 1; i < line->series->count; i++) {
        struct chart_point to = place(plot, line, i);

        fill_under(plot, from, to, line->color);
        ui_line(from.x, from.y, to.x, to.y, thickness, line->color);
        from = to;
    }
    ui_circle(from.x, from.y, end_radius, line->color);
}

void chart_line(struct rect r, const struct chart_line *line)
{
    bool mirrored = ui_mirror_pause();

    draw_line_chart(r, line);
    ui_mirror_resume(mirrored);
}
