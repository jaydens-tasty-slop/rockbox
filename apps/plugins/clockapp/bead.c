/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "bead.h"

#define TRACK_LINE (UI_SMALL ? 1 : 2)

void bead_draw_sized(struct point center, int radius, ui_color color)
{
    ui_circle_sub(center.x, center.y, 3 * radius, color, 30);
    ui_circle_sub(center.x, center.y, 2 * radius, color, 70);
    ui_circle_sub(center.x, center.y, radius, color, 255);
}

void bead_draw(struct point center, ui_color color)
{
    bead_draw_sized(center, BEAD_RADIUS, color);
}

static struct rect pixel_at(struct point point)
{
    return (struct rect){ point.x / UI_SUBPIXELS(1),
                          point.y / UI_SUBPIXELS(1), 1, 1 };
}

void redraw_around(struct point one, struct point other, int reach)
{
    struct rect both = rect_union(pixel_at(one), pixel_at(other));

    ui_redraw_rect(rect_inset(both, -reach, -reach));
}

void bead_redraw(struct point before, struct point after)
{
    if (before.x != after.x || before.y != after.y)
        redraw_around(before, after, 3 * BEAD_RADIUS / UI_SUBPIXELS(1) + 2);
}

/* ---- tracks ---- */

static bool is_upright(struct rect track)
{
    return track.h > track.w;
}

struct point track_point(struct rect track, int permille)
{
    struct point point = { UI_SUBPIXELS(rect_mid_x(track)),
                           UI_SUBPIXELS(rect_mid_y(track)) };

    if (is_upright(track))
        point.y = UI_SUBPIXELS(track.y) +
                  UI_SUBPIXELS(track.h) * permille / 1000;
    else
        point.x = UI_SUBPIXELS(track.x) +
                  UI_SUBPIXELS(track.w) * permille / 1000;
    return point;
}

void track_line(struct rect track, int from_permille, int to_permille,
                ui_color color, int opacity)
{
    struct rect line;

    if (is_upright(track)) {
        line = rect_centered(track, TRACK_LINE, track.h);
        line.y += track.h * from_permille / 1000;
        line.h = track.h * (to_permille - from_permille) / 1000;
    } else {
        line = rect_centered(track, track.w, TRACK_LINE);
        line.x += track.w * from_permille / 1000;
        line.w = track.w * (to_permille - from_permille) / 1000;
    }
    ui_fill_alpha(line, color, opacity);
}

void bead_track(struct rect track, int permille)
{
    track_line(track, 0, 1000, ui_colors.outline, 255);
    track_line(track, 0, permille, ui_colors.accent, 100);
    bead_draw(track_point(track, permille), ui_colors.accent);
}

void bead_track_redraw(struct rect track, int before, int after)
{
    bead_redraw(track_point(track, before), track_point(track, after));
}

int second_permille(const struct tm *time)
{
    return (time->tm_sec * 1000 + 500) / 60;
}
