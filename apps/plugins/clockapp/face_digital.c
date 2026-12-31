/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "faces.h"
#include "alarms.h"
#include "bead.h"
#include "calendar.h"
#include "state.h"

/* ---- monoline: the time on a line, the seconds and a bead under it ---- */

struct monoline { struct rect time, seconds, track, date, alarm; };

static struct monoline lay_out_monoline(struct rect area)
{
    struct monoline parts;
    int time_height = ui_digits_fit(area.w, area.h / 2, "00:00");
    int seconds_height = time_height * 3 / 8;
    int gap = ui_metrics.gap;
    int total = time_height + seconds_height + TRACK_SIZE +
                2 * ui_metrics.text + 4 * gap;

    area = face_below_buttons(area);
    area = rect_centered(area, area.w, MIN(total, area.h));
    parts.time = rect_cut_top(&area, time_height);
    rect_cut_top(&area, gap);
    parts.seconds = rect_cut_top(&area, seconds_height);
    rect_cut_top(&area, gap);
    parts.track = rect_cut_top(&area, TRACK_SIZE);
    rect_cut_top(&area, gap);
    parts.date = rect_cut_top(&area, ui_metrics.text);
    rect_cut_top(&area, gap);
    parts.alarm = area;
    return parts;
}

/* Returns AM, PM or "" */
static const char *time_digits(char digits[TIME_TEXT], const struct tm *time)
{
    const char *half = ui_format_clock_split(digits, TIME_TEXT,
                                             time->tm_hour, time->tm_min);
    bool colon_is_off = state.face.blink_colon && time->tm_sec % 2;

    if (colon_is_off)
        *rb->strchr(digits, ':') = ' ';
    return half;
}

static void two_digits(char digits[TIME_TEXT], int value)
{
    rb->snprintf(digits, TIME_TEXT, "%02d", value);
}

static void draw_next_alarm(struct rect r)
{
    char text[TIME_TEXT];
    int alarm = alarm_next(NULL), hour, minute;

    if (alarm < 0)
        return;
    alarm_ring_time(alarm, &hour, &minute);
    ui_format_clock(text, TIME_TEXT, hour, minute);
    r = rect_centered(r, ui_metrics.icon + ui_metrics.gap +
                         ui_text_width(text), r.h);
    ui_icon(rect_cut_left(&r, ui_metrics.icon), UI_ICON_BELL,
            ui_colors.text_dim);
    ui_text(r, text, ui_colors.text_dim, UI_RIGHT);
}

void draw_monoline(struct rect area, const struct tm *time)
{
    struct monoline parts = lay_out_monoline(area);
    char digits[TIME_TEXT];
    const char *half = time_digits(digits, time);

    ui_digits(parts.time, digits, ui_colors.text, UI_CENTER);
    ui_text(parts.seconds, half, ui_colors.text_dim, UI_LEFT);
    if (state.face.show_seconds) {
        two_digits(digits, time->tm_sec);
        ui_digits(parts.seconds, digits, ui_colors.text_dim, UI_RIGHT);
        bead_track(parts.track, second_permille(time));
    }
    face_draw_date(parts.date, time);
    draw_next_alarm(parts.alarm);
}

void redraw_monoline(struct rect area, const struct tm *before,
                     const struct tm *now)
{
    struct monoline parts = lay_out_monoline(area);
    char digits_before[TIME_TEXT], digits_now[TIME_TEXT];

    time_digits(digits_before, before);
    time_digits(digits_now, now);
    ui_redraw_digits(parts.time, digits_before, digits_now, UI_CENTER);
    if (!state.face.show_seconds)
        return;
    two_digits(digits_before, before->tm_sec);
    two_digits(digits_now, now->tm_sec);
    ui_redraw_digits(parts.seconds, digits_before, digits_now, UI_RIGHT);
    bead_track_redraw(parts.track, second_permille(before),
                      second_permille(now));
}

/* ---- stacked: the hour over the minute, a bead beside them ---- */

struct stacked { struct rect hour, minute, track, half, date; };

static struct stacked lay_out_stacked(struct rect area)
{
    struct stacked parts;

    area = face_below_buttons(area);
    parts.date = rect_cut_bottom(&area, ui_metrics.text);
    rect_cut_bottom(&area, 2 * ui_metrics.gap);
    parts.track = rect_cut_right(&area, TRACK_SIZE);
    parts.half = rect_cut_left(&area, TRACK_SIZE);

    int height = ui_digits_fit(area.w, (area.h - 2 * ui_metrics.gap) / 2,
                               "00");
    area = rect_centered(area, area.w, 2 * height + 2 * ui_metrics.gap);
    parts.track.y = area.y;
    parts.track.h = area.h;
    parts.hour = rect_cut_top(&area, height);
    parts.minute = rect_cut_bottom(&area, height);
    return parts;
}

void draw_stacked(struct rect area, const struct tm *time)
{
    struct stacked parts = lay_out_stacked(area);
    char digits[TIME_TEXT];
    const char *half = ui_format_clock_split(digits, TIME_TEXT,
                                             time->tm_hour, time->tm_min);

    *rb->strchr(digits, ':') = '\0';
    ui_digits(parts.hour, digits, ui_colors.accent, UI_CENTER);
    two_digits(digits, time->tm_min);
    ui_digits(parts.minute, digits, ui_colors.text, UI_CENTER);
    if (state.face.show_seconds)
        bead_track(parts.track, second_permille(time));
    if (half[0]) {
        parts.half.w = ui_text_width(half);
        ui_text(parts.half, half, ui_colors.text_dim, UI_LEFT);
    }
    face_draw_date(parts.date, time);
}

void redraw_stacked(struct rect area, const struct tm *before,
                    const struct tm *now)
{
    if (state.face.show_seconds)
        bead_track_redraw(lay_out_stacked(area).track,
                          second_permille(before), second_permille(now));
}
