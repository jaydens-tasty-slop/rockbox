/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A row of pixels is looked at on four lines. On each the shape is one run
 * from left to right, since it has no dents; a pixel that the runs cover in
 * part is mixed with what is there. */
#include "dice_polygon.h"

#define PIXEL         UI_SUBPIXELS(1)
#define LINES_A_ROW   4
#define SLOPE_BITS    12

struct edge { int top, bottom, top_x, slope; };
struct run { int left, right; };        /* right <= left: nothing */

/* Beyond any screen */
#define FAR UI_SUBPIXELS(1 << 15)

static int make_edges(struct edge *edges, const struct spot *corners,
                      int count)
{
    int made = 0;

    for (int i = 0; i < count; i++) {
        struct spot a = corners[i], b = corners[(i + 1) % count];
        struct spot top = a.y < b.y ? a : b, bottom = a.y < b.y ? b : a;

        if (a.y == b.y)
            continue;
        edges[made++] = (struct edge){
            top.y, bottom.y, top.x,
            (bottom.x - top.x) * (1 << SLOPE_BITS) / (bottom.y - top.y),
        };
    }
    return made;
}

static struct run run_on_line(const struct edge *edges, int count, int y)
{
    struct run run = { FAR, -FAR };

    for (int i = 0; i < count; i++) {
        const struct edge *edge = &edges[i];

        if (y < edge->top || y >= edge->bottom)
            continue;
        int x = edge->top_x + ((y - edge->top) * edge->slope >> SLOPE_BITS);
        run.left = MIN(run.left, x);
        run.right = MAX(run.right, x);
    }
    return run;
}

static int coverage(const struct run runs[LINES_A_ROW], int x)
{
    int covered = 0;

    for (int i = 0; i < LINES_A_ROW; i++)
        covered += MAX(MIN(runs[i].right, (x + 1) * PIXEL) -
                       MAX(runs[i].left, x * PIXEL), 0);
    return covered;
}

static void draw_row(const struct run runs[LINES_A_ROW], int y,
                     ui_color color)
{
    struct run outer = runs[0], inner = runs[0];

    for (int i = 1; i < LINES_A_ROW; i++) {
        outer.left = MIN(outer.left, runs[i].left);
        outer.right = MAX(outer.right, runs[i].right);
        inner.left = MAX(inner.left, runs[i].left);
        inner.right = MIN(inner.right, runs[i].right);
    }
    if (outer.right <= outer.left)
        return;

    int full_from = MAX(inner.left, 0) / PIXEL + 1;
    int full_to = MAX(inner.right, 0) / PIXEL;      /* one past the last */
    for (int x = MAX(outer.left, 0) / PIXEL;
         x <= MIN(outer.right / PIXEL, LCD_WIDTH - 1); x++) {
        if (x == full_from && full_to > full_from) {
            ui_fill((struct rect){ x, y, full_to - full_from, 1 }, color);
            x = full_to;
        }
        ui_fill_alpha((struct rect){ x, y, 1, 1 }, color,
                      coverage(runs, x) * 255 / (LINES_A_ROW * PIXEL));
    }
}

void polygon_fill(const struct spot *corners, int count, ui_color color)
{
    struct edge edges[MAX_POLYGON_CORNERS];
    int edge_count = make_edges(edges, corners, count);
    int top = FAR, bottom = 0;

    for (int i = 0; i < count; i++) {
        top = MIN(top, corners[i].y);
        bottom = MAX(bottom, corners[i].y);
    }
    top = MAX(top, 0) / PIXEL;
    bottom = MIN(bottom / PIXEL, LCD_HEIGHT - 1);
    for (int y = top; y <= bottom; y++) {
        struct run runs[LINES_A_ROW];

        for (int i = 0; i < LINES_A_ROW; i++)
            runs[i] = run_on_line(edges, edge_count, y * PIXEL +
                                  (2 * i + 1) * PIXEL / (2 * LINES_A_ROW));
        draw_row(runs, y, color);
    }
}
