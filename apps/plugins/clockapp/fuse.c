/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "fuse.h"
#include "bead.h"

#define CORD (UI_SMALL ? 3 : 5)         /* its thickness */

/* The cord lies low in the area, because the sparks fly up, and its ends
 * leave room for the glow */
static struct rect cord_area(struct rect r)
{
    int reach = 3 * BEAD_RADIUS / UI_SUBPIXELS(1);

    return (struct rect){ r.x + reach, r.y + r.h * 6 / 10, r.w - 2 * reach,
                          CORD };
}

/* What is burnt: a row of ash */
static void draw_ash(struct rect cord, int from_x)
{
    int radius = UI_SUBPIXELS(CORD) / 2 - 2;

    for (int x = from_x + CORD; x < rect_right(cord); x += CORD + 3)
        ui_circle_sub(UI_SUBPIXELS(x), UI_SUBPIXELS(rect_mid_y(cord)), radius,
                      ui_colors.outline, 255);
}

static void draw_sparks(struct point end)
{
    /* in tenths of the bead's radius */
    static const struct { signed char x, y; } sparks[] = {
        { 26, -20 }, { 30, -10 }, { 20, -30 },
    };

    for (unsigned i = 0; i < ARRAYLEN(sparks); i++)
        ui_circle_sub(end.x + sparks[i].x * BEAD_RADIUS / 10,
                      end.y + sparks[i].y * BEAD_RADIUS / 10,
                      BEAD_RADIUS / 4, ui_colors.negative, 200);
}

void fuse_draw(struct rect r, int permille)
{
    struct rect cord = cord_area(r), left = cord;
    struct point end = track_point(cord, permille);

    left.w = cord.w * permille / 1000;
    draw_ash(cord, rect_right(left));
    ui_fill_round(left, CORD / 2, ui_colors.text);
    bead_draw(end, ui_colors.negative);
    draw_sparks(end);
}

/* The ash moves with the flame, so all of it is drawn again */
void fuse_redraw(struct rect r, int before, int after)
{
    struct rect cord = cord_area(r), changed = r;
    int unburnt = cord.w * MIN(before, after) / 1000;

    if (before == after)
        return;
    changed.x += unburnt;
    changed.w -= unburnt;
    ui_redraw_rect(changed);
}
