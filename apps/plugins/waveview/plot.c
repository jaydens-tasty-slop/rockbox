/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "plot.h"
#include "texts.h"

#define FULL_LEVEL  32768
#define LINE_FRAMES 16                  /* in a column */

struct tones { ui_color peak, average, middle; };

/* ---- waves ---- */

struct span { int low, high; };         /* levels */

/* A column reaches to the one before it, so that a line has no holes */
static struct span joined(const struct overview *overview, int index, int lane)
{
    const struct column *column = &overview->columns[index];
    struct span span = { column->low[lane], column->high[lane] };

    if (index > 0) {
        const struct column *before = column - 1;
        span.low = MIN(span.low, before->high[lane]);
        span.high = MAX(span.high, before->low[lane]);
    }
    return span;
}

static void draw_span(struct rect lane, int x, struct span span,
                      ui_color color)
{
    int middle = rect_mid_y(lane), half = lane.h / 2 - 1;
    int top = middle - span.high * half / FULL_LEVEL;
    int bottom = middle - span.low * half / FULL_LEVEL;

    ui_fill((struct rect){ x, top, 1, bottom - top + 1 }, color);
}

static void draw_lane(struct rect r, const struct overview *overview,
                      int lane, const struct tones *tones)
{
    for (int i = 0; i < overview->count; i++) {
        struct rect line = { r.x + i, r.y, 1, r.h };
        if (!ui_visible(line))
            continue;
        int average = column_average(&overview->columns[i], lane);
        struct span peaks = joined(overview, i, lane);
        struct span mean = { MAX(-average, peaks.low),
                             MIN(average, peaks.high) };
        draw_span(r, line.x, peaks, tones->peak);
        if (mean.low < mean.high)
            draw_span(r, line.x, mean, tones->average);
    }
}

void plot_waves(struct rect r, const struct overview *overview)
{
    /* so close that it is a line, and has no average */
    bool is_line = overview->scale < LINE_FRAMES;
    struct tones tones = {
        .peak = ui_mix(ui_colors.surface, ui_colors.accent,
                       is_line ? 100 : 45),
        .average = ui_colors.accent,
        .middle = ui_colors.outline,
    };

    for (int lane = 0; lane < overview->lanes; lane++) {
        struct rect row = rect_row(r, lane, overview->lanes, 3);
        ui_fill(row, ui_colors.surface);
        ui_fill((struct rect){ row.x, rect_mid_y(row), row.w, 1 },
                tones.middle);
        draw_lane(row, overview, lane, &tones);
    }
}

/* ---- times ---- */

/* Milliseconds in so many columns */
static uint32_t span_time(const struct view *view, const struct wave *wave,
                          int columns)
{
    uint64_t frames = (uint64_t)view->scale * columns;

    return MIN(frames * 1000 / wave->rate + 1, UINT32_MAX);
}

static int time_x(const struct view *view, const struct wave *wave,
                  uint64_t milliseconds)
{
    uint64_t column = milliseconds * wave->rate / 1000 / view->scale;

    return (int64_t)column - view->first;
}

/* false: it would be cut off */
static bool draw_time(struct rect r, int x, uint32_t time, int decimals)
{
    int mark = UI_SMALL ? 2 : 4;
    char text[TEXT_SIZE];

    text_time(text, time, decimals);
    int width = ui_text_width(text);
    ui_fill((struct rect){ r.x + x, rect_bottom(r) - mark, 1, mark },
            ui_colors.text_dim);
    if (x + width > r.w)
        return false;
    ui_text((struct rect){ r.x + x, r.y, width, r.h - mark }, text,
            ui_colors.text_dim, UI_LEFT);
    return true;
}

void plot_times(struct rect r, const struct view *view,
                const struct wave *wave)
{
    uint32_t begin = wave_milliseconds(wave, view_frame(view, wave, 0));
    int decimals;
    uint32_t interval =
        ruler_interval(span_time(view, wave, UI_SMALL ? 40 : 70), &decimals);
    uint64_t time = (uint64_t)begin / interval * interval;
    int x;

    if (time_x(view, wave, time) < 0)
        time += interval;
    while ((x = time_x(view, wave, time)) < view->width) {
        if (!draw_time(r, x, time, decimals))
            break;
        time += interval;
    }
}
