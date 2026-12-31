/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "patch.h"

/* A row of pixels is looked at along this many lines, for smooth edges */
#define LINES       4
#define LINE_HEIGHT (16 / LINES)
#define FULL_COVER  (LINES * 16)

/* So many rows are worked out at a time */
#define BAND_ROWS   16
#define BAND_LINES  (BAND_ROWS * LINES)

struct span { int left, right; };       /* 1/16 px */

/* Where the outline crosses each line of the band; not at all: right < left */
static struct span band[BAND_LINES];
static int band_top;                    /* 1/16 px */
static int band_lines;

/* ---- the outline ---- */

/* The first line of the band at or below a height; may be outside it */
static int line_at(int y)
{
    return (y - band_top - LINE_HEIGHT / 2 + LINE_HEIGHT - 1) >> 2;
}

static void trace_edge(struct spot from, struct spot to)
{
    if (from.y > to.y) {
        struct spot lower = from;
        from = to;
        to = lower;
    }

    int first = MAX(line_at(from.y), 0), end = MIN(line_at(to.y), band_lines);
    if (first >= end)
        return;

    /* in 1/1024ths */
    int slope = (to.x - from.x) * 1024 / (to.y - from.y);
    int y = band_top + first * LINE_HEIGHT + LINE_HEIGHT / 2;
    int x = from.x * 1024 + (y - from.y) * slope;

    for (struct span *span = &band[first]; span < &band[end]; span++) {
        int crossing = x >> 10;

        if (crossing < span->left)
            span->left = crossing;
        if (crossing > span->right)
            span->right = crossing;
        x += slope * LINE_HEIGHT;
    }
}

static void trace_band(const struct spot *points, int count, int top_row,
                       int rows)
{
    band_top = top_row * 16;
    band_lines = rows * LINES;
    for (int i = 0; i < band_lines; i++)
        band[i] = (struct span){ INT_MAX, INT_MIN };
    for (int i = 0; i < count; i++)
        trace_edge(points[i], points[i + 1 < count ? i + 1 : 0]);
}

/* ---- filling ---- */

/* How much more of a pixel is covered than of the one before it, in lines
 * times 16. All 0 between two rows. */
static short steps[LCD_WIDTH + 2];

/* From this position on, all of the line is covered; or, `sign` -1, none */
static inline void add_step(int position, int sign)
{
    int part = position & 15;

    steps[position >> 4] += sign * (16 - part);
    steps[(position >> 4) + 1] += sign * part;
}

/* Returns what the pixel before `to` is covered with */
static int fill_edge(int row, int from, int to, int covered, ui_color color,
                     int opacity)
{
    static unsigned char opacities[LCD_WIDTH];

    for (int x = from; x < to; x++) {
        covered += steps[x];
        steps[x] = 0;
        opacities[x - from] = covered * opacity / FULL_COVER;
    }
    ui_cover_row(from, row, opacities, to - from, color);
    return covered;
}

/* `seen`: the columns of the clip, 1/16 px */
static void fill_row(const struct span spans[LINES], struct span seen, int row,
                     ui_color color, int opacity)
{
    struct span widest = { INT_MAX, INT_MIN };  /* that any line has */
    struct span shared = { INT_MIN, INT_MAX };  /* that they all have */

    for (int i = 0; i < LINES; i++) {
        int left = MAX(spans[i].left, seen.left);
        int right = MIN(spans[i].right, seen.right);

        if (left >= right) {            /* above, below or beside it all */
            shared.right = INT_MIN;
            continue;
        }
        add_step(left, 1);
        add_step(right, -1);
        widest.left = MIN(widest.left, left);
        widest.right = MAX(widest.right, right);
        shared.left = MAX(shared.left, left);
        shared.right = MIN(shared.right, right);
    }
    if (widest.right < widest.left)
        return;

    int first = widest.left >> 4, end = (widest.right + 15) >> 4;
    int inner = (shared.left + 15) >> 4, inner_end = shared.right >> 4;
    int covered = 0;

    if (inner < inner_end) {
        covered = fill_edge(row, first, inner, 0, color, opacity);
        covered += steps[inner];        /* and is FULL_COVER */
        steps[inner] = 0;
        ui_fill_alpha((struct rect){ inner, row, inner_end - inner, 1 },
                      color, opacity);
        first = inner_end;
    }
    fill_edge(row, first, end, covered, color, opacity);
    steps[end] = 0;
}

struct rect patch_bounds(const struct spot *points, int count)
{
    int left = points[0].x, right = left, top = points[0].y, bottom = top;

    for (int i = 1; i < count; i++) {
        left = MIN(left, points[i].x);
        right = MAX(right, points[i].x);
        top = MIN(top, points[i].y);
        bottom = MAX(bottom, points[i].y);
    }
    left >>= 4;
    top >>= 4;
    return (struct rect){ left, top, (right >> 4) + 1 - left,
                          (bottom >> 4) + 1 - top };
}

void patch_fill(const struct spot *points, int count, ui_color color,
                int opacity)
{
    struct rect clip = ui_clip_get();
    struct rect seen = rect_intersection(patch_bounds(points, count), clip);
    struct span columns = { clip.x * 16, rect_right(clip) * 16 };

    if (rect_is_empty(seen))
        return;
    for (int top = seen.y; top < rect_bottom(seen); top += BAND_ROWS) {
        int rows = MIN(BAND_ROWS, rect_bottom(seen) - top);

        trace_band(points, count, top, rows);
        for (int row = 0; row < rows; row++)
            fill_row(&band[row * LINES], columns, top + row, color, opacity);
    }
}

void patch_line(struct spot from, struct spot to, int thickness,
                ui_color color)
{
    int dx = to.x - from.x, dy = to.y - from.y;
    int larger = MAX(abs(dx), abs(dy)), smaller = MIN(abs(dx), abs(dy));
    int length = larger + smaller * 3 / 8;      /* within 7 percent */

    if (length == 0)
        return;

    /* half the thickness aside, and a little beyond the ends */
    struct spot aside = { -dy * thickness / (2 * length),
                          dx * thickness / (2 * length) };
    struct spot beyond = { dx * thickness / (5 * length),
                           dy * thickness / (5 * length) };
    struct spot corners[4] = {
        { from.x + aside.x - beyond.x, from.y + aside.y - beyond.y },
        { to.x + aside.x + beyond.x, to.y + aside.y + beyond.y },
        { to.x - aside.x + beyond.x, to.y - aside.y + beyond.y },
        { from.x - aside.x - beyond.x, from.y - aside.y - beyond.y },
    };
    patch_fill(corners, 4, color, 255);
}

void patch_stroke(const struct spot *points, int count, int thickness,
                  ui_color color)
{
    for (int i = 0; i + 1 < count; i++)
        ui_line_sub(points[i].x, points[i].y, points[i + 1].x,
                    points[i + 1].y, thickness, color, 255);
}
