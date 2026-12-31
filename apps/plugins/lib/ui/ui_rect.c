/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ui_mirror.h"
#include "ui_rect.h"

bool ui_mirrored;

struct rect rect_cut_top(struct rect *area, int height)
{
    struct rect strip = *area;

    strip.h = MIN(height, area->h);
    area->y += strip.h;
    area->h -= strip.h;
    return strip;
}

struct rect rect_cut_bottom(struct rect *area, int height)
{
    struct rect strip = *area;

    strip.h = MIN(height, area->h);
    strip.y = rect_bottom(*area) - strip.h;
    area->h -= strip.h;
    return strip;
}

static struct rect cut_side(struct rect *area, int width, bool is_right)
{
    struct rect strip = *area;

    strip.w = MIN(width, area->w);
    area->w -= strip.w;
    if (is_right)
        strip.x += area->w;
    else
        area->x += strip.w;
    return strip;
}

struct rect rect_cut_left(struct rect *area, int width)
{
    return cut_side(area, width, ui_mirrored);
}

struct rect rect_cut_right(struct rect *area, int width)
{
    return cut_side(area, width, !ui_mirrored);
}

struct rect rect_inset(struct rect r, int dx, int dy)
{
    return (struct rect){ r.x + dx, r.y + dy, r.w - 2 * dx, r.h - 2 * dy };
}

struct rect rect_offset(struct rect r, int dx, int dy)
{
    return (struct rect){ r.x + dx, r.y + dy, r.w, r.h };
}

struct rect rect_centered(struct rect r, int w, int h)
{
    return (struct rect){ r.x + (r.w - w) / 2, r.y + (r.h - h) / 2, w, h };
}

/* Part `index` of a length split into `count` with gaps: where it starts and
 * how long it is */
static void split(int length, int index, int count, int gap,
                  int *start, int *size)
{
    int usable = length - (count - 1) * gap;
    int each = usable / count, rest = usable % count;

    *start = index * (each + gap) + MIN(index, rest);
    *size = each + (index < rest ? 1 : 0);
}

struct rect rect_column(struct rect r, int index, int count, int gap)
{
    int start, size;

    split(r.w, index, count, gap, &start, &size);
    if (ui_mirrored)
        start = r.w - start - size;
    return (struct rect){ r.x + start, r.y, size, r.h };
}

struct rect rect_row(struct rect r, int index, int count, int gap)
{
    int start, size;

    split(r.h, index, count, gap, &start, &size);
    return (struct rect){ r.x, r.y + start, r.w, size };
}

struct rect rect_cell(struct rect r, int column, int columns,
                      int row, int rows, int gap)
{
    return rect_column(rect_row(r, row, rows, gap), column, columns, gap);
}

bool rect_contains(struct rect r, int x, int y)
{
    return x >= r.x && x < rect_right(r) && y >= r.y && y < rect_bottom(r);
}

bool rect_overlaps(struct rect a, struct rect b)
{
    return !rect_is_empty(rect_intersection(a, b));
}

struct rect rect_union(struct rect a, struct rect b)
{
    int left = MIN(a.x, b.x), top = MIN(a.y, b.y);

    return (struct rect){
        left, top,
        MAX(rect_right(a), rect_right(b)) - left,
        MAX(rect_bottom(a), rect_bottom(b)) - top,
    };
}

struct rect rect_intersection(struct rect a, struct rect b)
{
    int left = MAX(a.x, b.x), top = MAX(a.y, b.y);

    return (struct rect){
        left, top,
        MIN(rect_right(a), rect_right(b)) - left,
        MIN(rect_bottom(a), rect_bottom(b)) - top,
    };
}
