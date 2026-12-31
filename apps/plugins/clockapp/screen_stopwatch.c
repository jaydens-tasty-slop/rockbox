/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The stopwatch: its time, a bead that races the last lap, and the laps. */
#include "clock.h"
#include "action_bar.h"
#include "bead.h"
#include "big_time.h"
#include "calendar.h"
#include "stopwatch.h"

#define RUNNING_TICK_HZ (UI_TOUCH ? 25 : 10)

/* Where the last lap's time ends on the track; the bead goes on to the end */
#define LAP_MARK        800
#define LAPS_TO_COMPARE 3       /* fewer: no lap is marked as best or worst */

static int32_t shown;           /* the time, read once for each frame */

/* ---- the time ---- */

struct layout {
    char seconds[TIME_TEXT], hundredths[8];
    struct rect seconds_area, hundredths_area, track, laps;
};

static void lay_out_digits(struct layout *layout, struct rect area)
{
    char text[TIME_TEXT];
    char *point;

    format_duration(text, shown, HUNDREDTHS);
    point = rb->strrchr(text, '.');
    rb->strlcpy(layout->hundredths, point, sizeof(layout->hundredths));
    ui_number_signs(layout->hundredths);
    *point = '\0';
    rb->strcpy(layout->seconds, text);

    /* the hundredths take a quarter, at less than half the height */
    struct rect room = { area.x, area.y, area.w * 3 / 4, area.h };
    int height = big_time_height(room, layout->seconds);
    int small = height * 4 / 10, gap = UI_SMALL ? 2 : 4;
    int width = ui_digits_width(height, layout->seconds);
    int small_width = ui_digits_width(small, layout->hundredths);

    area = rect_centered(area, width + gap + small_width, height);
    bool mirrored = ui_mirror_pause();
    layout->seconds_area = rect_cut_left(&area, width);
    rect_cut_left(&area, gap);
    layout->hundredths_area = rect_cut_bottom(&area, small);
    ui_mirror_resume(mirrored);
}

static struct layout lay_out(void)
{
    struct layout layout;
    struct rect area = ui_screen_area();

    rect_cut_top(&area, ui_metrics.header);
    lay_out_digits(&layout, rect_cut_top(&area, area.h * 3 / 10));
    layout.track = rect_cut_top(&area, TRACK_SIZE);
    layout.laps = area;
    return layout;
}

/* ---- the track ---- */

/* Once round in a minute, or against the last lap once there is one */
static int bead_permille(int32_t time)
{
    int32_t lap = stopwatch_lap_time(state.stopwatch.laps);
    int32_t since_lap = time - stopwatch_lap_end(state.stopwatch.laps);

    if (!state.stopwatch.laps)
        return time % CS_PER_MINUTE * 1000 / CS_PER_MINUTE;
    /* in tenths: an hour's lap must not overflow */
    return MIN(since_lap / 10 * LAP_MARK / (lap / 10 + 1), 1000);
}

static void draw_track(struct rect track)
{
    int bead = bead_permille(shown);

    if (!state.stopwatch.laps) {
        bead_track(track, bead);
        return;
    }
    struct point mark = track_point(track, LAP_MARK);
    struct rect mark_line = { mark.x / UI_SUBPIXELS(1), track.y + track.h / 4,
                              1, track.h / 2 };
    bool is_slower = bead > LAP_MARK;

    track_line(track, 0, 1000, ui_colors.outline, 255);
    track_line(track, 0, MIN(bead, LAP_MARK), ui_colors.accent, 100);
    if (is_slower)
        track_line(track, LAP_MARK, bead, ui_colors.negative, 255);
    ui_fill(mark_line, ui_colors.text);
    bead_draw(track_point(track, bead),
              is_slower ? ui_colors.negative : ui_colors.accent);
}

/* ---- the laps, the newest first ---- */

/* The name's and the lap's; the total has the rest */
static int lap_columns_width(struct rect row)
{
    return row.w * 6 / 10;
}

/* With a large font there may be no room for the time since the start */
static bool total_fits(int width)
{
    return !ui_has_large_font() || ui_is_read() ||
           ui_text_width("10") + 2 * ui_text_width("0:00.00") +
           2 * ui_metrics.gap <= width;
}

static void draw_columns(struct rect row, const char *name, const char *lap,
                         const char *total, ui_color lap_color)
{
    ui_text(row, name, ui_colors.text_dim, UI_LEFT);
    if (total_fits(row.w)) {
        ui_text(row, total, ui_colors.text_dim, UI_RIGHT);
        row = rect_cut_left(&row, lap_columns_width(row));
    } else
        rect_cut_left(&row, ui_text_width(name) + ui_metrics.gap);
    ui_text(row, lap, lap_color, UI_RIGHT);
}

static ui_color lap_color(int32_t time)
{
    int32_t shortest, longest;

    stopwatch_lap_extremes(&shortest, &longest);
    if (stopwatch_laps_kept() < LAPS_TO_COMPARE || shortest == longest)
        return ui_colors.text;
    return time == shortest ? ui_colors.positive
         : time == longest ? ui_colors.negative : ui_colors.text;
}

static void draw_lap(struct rect r, int index, bool focused)
{
    int lap = state.stopwatch.laps - index;
    int32_t time = stopwatch_lap_time(lap);
    char name[32], lap_text[TIME_TEXT], total_text[TIME_TEXT];

    (void)focused;
    rb->snprintf(name, sizeof(name), UI_SMALL ? "%d" : ui_tr(CLOCK_LAP_NUMBER),
                 lap);
    format_duration(lap_text, time, HUNDREDTHS);
    if ((UI_TIGHT || ui_has_large_font()) &&
        ui_text_width(name) + ui_text_width(lap_text) >
            (total_fits(r.w) ? lap_columns_width(r) : r.w) - ui_metrics.gap)
        rb->snprintf(name, sizeof(name), "%d", lap);    /* a large font */
    format_duration(total_text, stopwatch_lap_end(lap), HUNDREDTHS);
    ui_number_signs(lap_text);
    ui_number_signs(total_text);
    draw_columns(r, name, lap_text, total_text, lap_color(time));
}

static struct ui_list laps = { .draw_row = draw_lap };

static void draw_laps(struct rect area)
{
    laps.count = stopwatch_laps_kept();
    laps.row_height = ui_metrics.text + (UI_SMALL ? 1 : 5);
    if (UI_SMALL && !ui_has_few_lines()) {
        struct rect heading = rect_cut_top(&area, laps.row_height);
        draw_columns(rect_inset(heading, ui_metrics.gap, 0), "#",
                     ui_tr(CLOCK_LAP), ui_tr(CLOCK_TOTAL), ui_colors.text_dim);
    } else if (!laps.count)
        ui_text(rect_cut_top(&area, ui_metrics.row), ui_tr(CLOCK_NO_LAPS),
                ui_colors.text_dim, UI_CENTER);
    ui_list(area, &laps);
}

/* ---- the two actions ---- */

static void set_tick_rate(void)
{
    ui_set_tick_rate(stopwatch_is_running() ? RUNNING_TICK_HZ : 0);
}

static void start(void)
{
    stopwatch_start();
    set_tick_rate();
}

static void say(int32_t time)
{
    char text[TIME_TEXT];

    if (!ui_speaks())
        return;
    format_duration(text, time, TENTHS);
    ui_say(text);
}

static void stop(void)
{
    stopwatch_stop();
    say(stopwatch_value());
    set_tick_rate();
}

static void lap(void)
{
    stopwatch_lap();
    say(stopwatch_lap_time(state.stopwatch.laps));
    ui_list_show(&laps, 0);
}

static const struct action_bar while_running = {
    .main = { CLOCK_STOP, UI_NEGATIVE, stop },
    .second = { CLOCK_LAP, UI_SECONDARY, lap },
};
static const struct action_bar while_stopped = {
    .main = { CLOCK_START, UI_POSITIVE, start },
    .second = { CLOCK_RESET, UI_SECONDARY, stopwatch_reset },
};

static const struct action_bar *actions(void)
{
    return stopwatch_is_running() ? &while_running : &while_stopped;
}

/* ---- the screen ---- */

static void draw(void)
{
    struct layout layout = lay_out();
    struct rect area = ui_screen_area();
    char time[TIME_TEXT];

    if (ui_is_read()) {
        format_duration(time, shown, TENTHS);
        ui_name(UI_ID_SCREEN, time);
    }
    ui_header(&area, ui_tr(CLOCK_STOPWATCH), true);
    action_bar_draw(&area, actions());
    layout.laps = rect_intersection(layout.laps, area);

    ui_digits(layout.seconds_area, layout.seconds, ui_colors.text, UI_LEFT);
    ui_digits(layout.hundredths_area, layout.hundredths, ui_colors.text,
              UI_LEFT);
    draw_track(layout.track);
    draw_laps(layout.laps);
}

static void tick(void)
{
    struct layout before = lay_out(), now;
    int bead_before = bead_permille(shown);

    shown = stopwatch_value();
    now = lay_out();
    if (rb->memcmp(&before.seconds_area, &now.seconds_area,
                   sizeof(now.seconds_area))) {
        ui_redraw();                    /* a digit more */
        return;
    }
    ui_redraw_digits(now.seconds_area, before.seconds, now.seconds, UI_LEFT);
    ui_redraw_digits(now.hundredths_area, before.hundredths, now.hundredths,
                     UI_LEFT);
    bead_track_redraw(now.track, bead_before, bead_permille(shown));
}

static void enter(void)
{
    set_tick_rate();
    shown = stopwatch_value();
}

static bool event(const struct ui_event *event)
{
    if (ui_list_event(&laps, event))
        return true;
    if (action_bar_event(actions(), event)) {
        shown = stopwatch_value();
        return true;
    }
    if (event->type != UI_KEY_MENU)
        return false;
    clock_menu(CLOCK_STOPWATCH, NULL, 0);
    return true;
}

void stopwatch_open(void)
{
    static const struct ui_screen stopwatch_screen = {
        .name = "stopwatch", .enter = enter, .draw = draw, .event = event,
        .tick = tick,
    };

    ui_push(&stopwatch_screen);
}
