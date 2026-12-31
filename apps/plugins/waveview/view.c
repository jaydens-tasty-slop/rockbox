/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "overview.h"
#include "view.h"

static uint32_t scale_at(const struct view *view, const struct wave *wave,
                         int zoom)
{
    uint32_t scale = overview_fit(wave, view->width) >> zoom;

    return scale ? scale : 1;
}

void view_reset(struct view *view, const struct wave *wave, int width)
{
    *view = (struct view){ .width = width };
    view->scale = scale_at(view, wave, 0);
}

bool view_can_zoom_in(const struct view *view)
{
    return view->scale > 1;
}

void view_scroll_to(struct view *view, const struct wave *wave, int64_t first)
{
    int64_t last = (int64_t)overview_total(wave, view->scale) - view->width;

    if (first > last)
        first = last;
    view->first = first < 0 ? 0 : first;
}

void view_zoom(struct view *view, const struct wave *wave, int steps, int x)
{
    uint64_t frame = ((uint64_t)view->first + x) * view->scale;

    while (steps < 0 && view->zoom > 0) {
        view->zoom--;
        steps++;
    }
    while (steps > 0 && scale_at(view, wave, view->zoom) > 1) {
        view->zoom++;
        steps--;
    }
    view->scale = scale_at(view, wave, view->zoom);
    view_scroll_to(view, wave, (int64_t)(frame / view->scale) - x);
}

uint32_t view_frame(const struct view *view, const struct wave *wave, int x)
{
    uint64_t frame = ((uint64_t)view->first + (x < 0 ? 0 : x)) * view->scale;

    return frame >= wave->frames ? wave->frames - 1 : frame;
}

int64_t view_x(const struct view *view, uint32_t frame)
{
    return (int64_t)(frame / view->scale) - view->first;
}

void view_show_marker(struct view *view, const struct wave *wave)
{
    int64_t x = view_x(view, view->marker);
    int edge = view->width / 8;

    if (x < edge)
        view_scroll_to(view, wave, view->first + x - edge);
    else if (x >= view->width - edge)
        view_scroll_to(view, wave, view->first + x - view->width + edge + 1);
}

void view_move_marker(struct view *view, const struct wave *wave, int columns)
{
    int64_t marker = view->marker + (int64_t)columns * view->scale;

    if (marker >= wave->frames)
        marker = wave->frames - 1;
    view->marker = marker < 0 ? 0 : marker;
    view_show_marker(view, wave);
}
