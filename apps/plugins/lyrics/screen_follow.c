/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The lyrics in time with the song that plays. */
#include "lyrics_app.h"
#include "controls.h"
#include "loader.h"
#include "options.h"
#include "view.h"

#define RESTING_RATE    10              /* ticks a second */
#define MOVING_RATE     30
#define LOOK_TIME       (6 * HZ)        /* then the view goes back */
#define STOPPED_TIME    HZ              /* between two songs it may stop */

enum { ID_RETURN = 1 };

static long looked_at;                  /* tick */
static long played_at;
static bool was_dark;

static struct rect lyrics_area(void)
{
    struct rect area = ui_screen_area();

    rect_cut_top(&area, ui_corner_rows());
    return rect_inset(area, 0, UI_TOUCH ? ui_metrics.margin : 2);
}

static void show_lyrics(void)
{
    if (loader_state() == LOADING_DONE) {
        view_open(lyrics_area());
        if (lyrics.is_full)
            ui_toast(ui_tr(LYRICS_CUT_OFF));
    }
    ui_redraw();
}

/* ---- time ---- */

/* The library starts its clock anew with each call: only for a change */
static void set_rate(int rate)
{
    static int present;

    if (rate != present || !rate)
        ui_set_tick_rate(rate);
    present = rate;
}

static void song_changed(void)
{
    ui_log("song %s", song.path);
    loader_start();
    controls_show_song();
    ui_redraw();
}

/* true: the screen is off, and nothing is worth drawing */
static bool is_dark(void)
{
    bool dark = !rb->is_backlight_on(true);

    if (was_dark && !dark)
        ui_redraw();
    was_dark = dark;
    return dark;
}

static void tick(void)
{
    bool is_playing = song_state() == SONG_PLAYING;

    if (song_update())
        song_changed();
    if (lyrics_song_plays())
        played_at = *rb->current_tick;
    else if (TIME_AFTER(*rb->current_tick, played_at + STOPPED_TIME)) {
        ui_replace(&read_screen);
        return;
    }
    if (loader_step()) {
        view_new_lyrics();
        show_lyrics();
    }
    if (is_dark()) {
        set_rate(RESTING_RATE);
        return;
    }
    controls_tick();
    if (loader_state() == LOADING_DONE)
        view_set_time(song_position(), is_playing);
    if (view_is_looking() && TIME_AFTER(*rb->current_tick,
                                        looked_at + LOOK_TIME))
        view_return();
    set_rate(ui_overlay_is_sliding(&controls) || loader_state() == LOADING
             ? MOVING_RATE : view_tick_rate());
}

/* ---- drawing ---- */

/* The way back to the song, while looking around */
static void draw_return(void)
{
    struct rect corner = ui_screen_area();
    int size = ui_metrics.button;

    if (!UI_TOUCH || !view_is_looking() || ui_overlay_is_shown(&controls))
        return;
    corner = rect_cut_bottom(&corner, size);
    ui_icon_button(rect_cut_right(&corner, size), UI_ICON_NOTE, UI_PRIMARY,
                   ID_RETURN);
}

/* With keys: what Select does with the line that is marked */
static void draw_look_hint(void)
{
    int line = view_marked_line();
    struct rect area = ui_screen_area();
    char time[12], hint[40];

    if (UI_TOUCH || !view_is_looking() || line < 0)
        return;
    ui_format_seconds(time, sizeof(time), lyrics.lines[line].time / 1000);
    rb->snprintf(hint, sizeof(hint), ui_tr(LYRICS_PLAY_FROM), time);
    ui_key_hint(&area, hint, NULL);
}

/* Also when the controls are away */
static void draw_pause_mark(void)
{
    struct rect corner = lyrics_area();
    int size = ui_metrics.icon;

    if (song_state() != SONG_PAUSED)
        return;
    corner = rect_cut_top(&corner, size);
    ui_icon(rect_cut_left(&corner, size), UI_ICON_PAUSE, ui_colors.accent);
}

static void draw(void)
{
    if (loader_state() == LOADING_DONE)
        view_draw();
    else
        lyrics_draw_missing(controls_free_area());
    draw_pause_mark();
    draw_return();
    draw_look_hint();
    controls_draw();
}

/* ---- events ---- */

static void open_menu(void)
{
    enum { TIMING, TAP_ALONG, ACTIONS };
    const char *actions[ACTIONS] = {
        [TIMING] = ui_tr(lyrics.is_timed ? LYRICS_TIMING : LYRICS_SPEED),
        [TAP_ALONG] = ui_tr(LYRICS_TAP_ALONG),
    };
    bool has_lyrics = loader_state() == LOADING_DONE;
    int chosen = lyrics_menu(actions, has_lyrics ? ACTIONS : 0);

    /* in again: the library looks at keep_awake then */
    ui_replace(&follow_screen);
    if (chosen == TIMING)
        timing_open();
    else if (chosen == TAP_ALONG)
        tap_open();
}

static void play_from(int line)
{
    if (line >= 0)
        song_seek(lyrics.lines[line].time);
    view_return();
}

static void look(int step)
{
    looked_at = *rb->current_tick;
    if (loader_state() != LOADING_DONE)
        return;
    if (lyrics.is_timed)
        view_mark_next(step);
    else
        view_scroll_rows(2 * step);
}

static bool key_with_controls(enum ui_event_type key)
{
    switch (key) {
    case UI_KEY_UP:
        controls_change_volume(1);
        return true;
    case UI_KEY_DOWN:
        controls_change_volume(-1);
        return true;
    case UI_KEY_BACK:
        controls_hide();
        return true;
    default:
        return false;                   /* the library moves the focus */
    }
}

static bool key_event(enum ui_event_type key)
{
    if (key == ui_onward_key()) {
        view_return();
        controls_show();
        return true;
    }
    if (key == ui_backward_key())
        key = UI_KEY_BACK;
    switch (key) {
    case UI_KEY_MENU:
        open_menu();
        return true;
    case UI_KEY_UP:
        look(-1);
        return true;
    case UI_KEY_DOWN:
        look(1);
        return true;
    case UI_KEY_SELECT:
        if (view_is_looking())
            play_from(view_marked_line());
        else
            song_pause(song_state() == SONG_PLAYING);
        return true;
    case UI_KEY_BACK:
        if (!view_is_looking())
            return false;               /* leave */
        view_return();
        return true;
    default:
        return false;
    }
}

static void tapped(int y)
{
    if (view_is_looking() && view_line_at_height(y) >= 0)
        play_from(view_line_at_height(y));
    else if (ui_overlay_is_shown(&controls))
        controls_hide();
    else
        controls_show();
}

static bool touch_event(const struct ui_event *event)
{
    static int last_y;

    looked_at = *rb->current_tick;
    switch (event->type) {
    case UI_TOUCH_DOWN:
        last_y = event->y;
        return false;
    case UI_TOUCH_DRAG:
        view_scroll(last_y - event->y);
        last_y = event->y;
        controls_hide();
        return true;
    case UI_TOUCH_UP:
        view_fling(event->velocity_y);
        return true;
    default:
        tapped(event->y);
        return true;
    }
}

static bool event(const struct ui_event *event)
{
    set_rate(MOVING_RATE);              /* until tick() finds it at rest */
    if (controls_event(event))
        return true;
    if (event->type == UI_ACTIVATE) {
        view_return();
        return true;
    }
    if (event->type >= UI_TOUCH_DOWN)
        return touch_event(event);
    if (ui_overlay_is_shown(&controls) && event->type != UI_KEY_MENU)
        return key_with_controls(event->type);
    return key_event(event->type);
}

static void enter(void)
{
    follow_screen.keep_awake = options.keep_awake;
    played_at = *rb->current_tick;
    set_rate(0);
    set_rate(MOVING_RATE);
    show_lyrics();
}

struct ui_screen follow_screen = {
    .name = "follow", .enter = enter, .draw = draw, .event = event,
    .tick = tick,
};
