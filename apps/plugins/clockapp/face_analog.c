/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The two faces with hands. They differ in the border the hands, marks and
 * bead follow: a circle or a rounded square. */
#include "faces.h"
#include "fixedpoint.h"
#include "alarms.h"
#include "bead.h"
#include "calendar.h"
#include "state.h"

/* Lengths are in UI_SUBPIXELS() */
struct dial {
    struct rect border;         /* in pixels */
    struct point center;
    int half_width, half_height;
    int corner;                 /* the radius of the corners */
    bool is_round;
};

static struct dial make_dial(struct rect area)
{
    bool is_round = state.face.look[FACE_ANALOG] == LOOK_ROUND_DIAL;
    int inset = UI_SMALL ? 1 : 2;

    if (!is_round)              /* its corners would meet the buttons */
        area = face_below_buttons(area);

    struct dial dial = { .border = rect_inset(area, inset, inset),
                         .is_round = is_round };
    if (is_round) {
        int size = MIN(dial.border.w, dial.border.h) / 2 * 2;
        dial.border = rect_centered(dial.border, size, size);
    }
    dial.center = (struct point){ UI_SUBPIXELS(rect_mid_x(dial.border)),
                                  UI_SUBPIXELS(rect_mid_y(dial.border)) };
    dial.half_width = UI_SUBPIXELS(dial.border.w) / 2;
    dial.half_height = UI_SUBPIXELS(dial.border.h) / 2;
    dial.corner = is_round ? dial.half_width : dial.half_width / 3;
    return dial;
}

/* ---- places on the dial ---- */

/* The point at a distance from the middle, clockwise from 12 o'clock */
static struct point point_at(const struct dial *dial, int degrees,
                             int distance)
{
    degrees %= 360;
    return (struct point){
        dial->center.x + distance * fp14_sin(degrees) / (1 << 14),
        dial->center.y - distance * fp14_cos(degrees) / (1 << 14),
    };
}

static bool is_inside_border(const struct dial *dial, struct point point)
{
    int x = abs(point.x - dial->center.x), y = abs(point.y - dial->center.y);
    int into_corner_x = x - (dial->half_width - dial->corner);
    int into_corner_y = y - (dial->half_height - dial->corner);

    if (into_corner_x > 0 && into_corner_y > 0)
        return into_corner_x * into_corner_x + into_corner_y * into_corner_y
               <= dial->corner * dial->corner;
    return x <= dial->half_width && y <= dial->half_height;
}

/* How far the border is in this direction */
static int border_distance(const struct dial *dial, int degrees)
{
    int inside = 0, outside = dial->half_width + dial->half_height;

    if (dial->is_round)
        return dial->half_width;
    while (outside - inside > 1) {
        int middle = (inside + outside) / 2;
        if (is_inside_border(dial, point_at(dial, degrees, middle)))
            inside = middle;
        else
            outside = middle;
    }
    return inside;
}

/* A part of the way to the border */
static struct point dial_point(const struct dial *dial, int degrees,
                               int percent)
{
    return point_at(dial, degrees,
                    border_distance(dial, degrees) * percent / 100);
}

/* A percentage of the dial's size, for how thick things are */
static int dial_share(const struct dial *dial, int percent)
{
    return MIN(dial->half_width, dial->half_height) * percent / 100;
}

/* ---- hands ---- */

struct hand { int from, to, thickness; };       /* all in percent */

static const struct hand hour_hand = { 14, 52, 7 };
static const struct hand minute_hand = { 14, 82, 4 };

static int hour_degrees(int hour, int minute)
{
    return hour % 12 * 30 + minute / 2;
}

static int minute_degrees(const struct tm *time)
{
    return time->tm_min * 6 + time->tm_sec / 10;
}

struct line { struct point from, to; };

static struct line hand_line(const struct dial *dial, const struct hand *hand,
                             int degrees)
{
    return (struct line){ dial_point(dial, degrees, hand->from),
                          dial_point(dial, degrees, hand->to) };
}

static void draw_hand(const struct dial *dial, const struct hand *hand,
                      int degrees)
{
    struct line line = hand_line(dial, hand, degrees);

    ui_line_sub(line.from.x, line.from.y, line.to.x, line.to.y,
                dial_share(dial, hand->thickness), ui_colors.text, 255);
}

static void redraw_hand(const struct dial *dial, const struct hand *hand,
                        int degrees)
{
    struct line line = hand_line(dial, hand, degrees);

    redraw_around(line.from, line.to,
                  dial_share(dial, hand->thickness) / UI_SUBPIXELS(2) + 2);
}

/* ---- the rest of the dial ---- */

static void draw_mark(const struct dial *dial, int hour)
{
    bool is_quarter = hour % 3 == 0;
    struct point outer = dial_point(dial, hour * 30, 96);
    struct point inner = dial_point(dial, hour * 30, is_quarter ? 80 : 86);
    int thickness = MAX(dial_share(dial, is_quarter ? 4 : 3), 24);

    ui_line_sub(inner.x, inner.y, outer.x, outer.y, thickness,
                is_quarter ? ui_colors.text : ui_colors.text_dim, 255);
}

static void draw_border(const struct dial *dial)
{
    int thickness = UI_SMALL ? 1 : 2;

    ui_outline_round(dial->border, dial->corner / UI_SUBPIXELS(1), thickness,
                     ui_colors.outline);
    for (int hour = 0; hour < 12; hour++)
        draw_mark(dial, hour);
}

static void draw_alarm_dot(const struct dial *dial)
{
    int alarm = alarm_next(NULL), hour, minute;
    struct point dot;

    if (alarm < 0)
        return;
    alarm_ring_time(alarm, &hour, &minute);
    dot = dial_point(dial, hour_degrees(hour, minute), 91);
    ui_circle_sub(dot.x, dot.y, dial_share(dial, 4), ui_colors.negative, 255);
}

static void draw_date(const struct dial *dial, const struct tm *time)
{
    char text[UI_DATE_TEXT];
    struct rect line = { dial->border.x, 0, dial->border.w, ui_metrics.text };

    ui_format_weekday_day(text, time);
    line.y = rect_mid_y(dial->border) + dial->border.h / 5 - line.h / 2;
    ui_text(line, text, ui_colors.text_dim, UI_CENTER);
}

void draw_dial(struct rect area, const struct tm *time)
{
    struct dial dial = make_dial(area);

    if (state.face.dial_border)
        draw_border(&dial);
    draw_alarm_dot(&dial);
    if (state.face.dial_date && state.face.date_format != DATE_NONE)
        draw_date(&dial, time);
    draw_hand(&dial, &hour_hand, hour_degrees(time->tm_hour, time->tm_min));
    draw_hand(&dial, &minute_hand, minute_degrees(time));
    ui_ring(rect_mid_x(dial.border), rect_mid_y(dial.border),
            dial_share(&dial, 9) / UI_SUBPIXELS(1), UI_SMALL ? 1 : 2,
            ui_colors.accent);
    if (state.face.dial_seconds)
        bead_draw(dial_point(&dial, time->tm_sec * 6, 100), ui_colors.accent);
}

void redraw_dial(struct rect area, const struct tm *before,
                 const struct tm *now)
{
    struct dial dial = make_dial(area);

    if (state.face.dial_seconds)
        bead_redraw(dial_point(&dial, before->tm_sec * 6, 100),
                    dial_point(&dial, now->tm_sec * 6, 100));
    if (minute_degrees(before) != minute_degrees(now)) {
        redraw_hand(&dial, &minute_hand, minute_degrees(before));
        redraw_hand(&dial, &minute_hand, minute_degrees(now));
    }
}
