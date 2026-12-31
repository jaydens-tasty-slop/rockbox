/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Tap along: the song plays, and each line gets the time at which the user
 * taps. For text without times, and to correct wrong ones. */
#include "lyrics_app.h"
#include "loader.h"
#include "panel.h"
#include "save.h"
#include "view.h"

/* A tap comes this much after what was heard (ms). Select counts when it is
 * let go, as holding it is the menu. */
#define TAP_LATE        200
#define SELECT_LATE     300
#define BACK_BEFORE     3000            /* where to go on after a step back */

enum { ID_NOW = 1, ID_BACK, ID_PAUSE };

static bool is_open, was_plain;
static int next;                        /* line to tap for */
static int tapped;                      /* how many were */
static int32_t end;                     /* of the song */

/* ---- the times ---- */

static void set_line_time(int line, int32_t time)
{
    int following = lyrics_following(&lyrics, line);

    for (int i = line; i < following; i++)
        lyrics.lines[i].time = time;
}

static void hold_next(int line)
{
    next = line;
    view_hold_line(line);
}

/* The ones not tapped for lie evenly between the others */
static void write_times(bool can_ask)
{
    if (was_plain) {
        lyrics_spread_times(&lyrics, end);
        lyrics.is_timed = false;        /* its blank lines have no time */
    }
    if (can_ask)
        save_lyrics_asking(0);
    else if (!save_replaces_another())
        save_lyrics(0);
}

static void finish(bool can_ask)
{
    is_open = false;
    if (tapped > 0 && ui_confirm(ui_tr(LYRICS_SAVE_TIMES)))
        write_times(can_ask);
    else
        loader_reload();
}

/* USB or no more power: a new file harms nobody, the user's own isn't
 * changed without a yes */
void tap_abandon(bool can_ask)
{
    if (!is_open)
        return;
    if (can_ask)
        finish(true);
    else if (tapped > 0 && was_plain)
        write_times(false);
    is_open = false;
}

static void close_screen(void)
{
    finish(true);
    ui_pop();
}

static void tap(int late)
{
    int before = lyrics_next_sung(&lyrics, next, -1);
    int32_t earliest = before >= 0 ? lyrics.lines[before].time : 0;
    int following;

    if (song_state() != SONG_PLAYING)
        return;
    set_line_time(next, MAX(song_position() - late, earliest));
    tapped++;
    following = lyrics_next_sung(&lyrics, next, 1);
    if (following < 0)
        close_screen();
    else
        hold_next(following);
}

static void step_back(void)
{
    int before = lyrics_next_sung(&lyrics, next, -1);

    if (before < 0)
        return;
    song_seek(lyrics.lines[before].time - BACK_BEFORE);
    if (was_plain)
        set_line_time(before, TIME_UNKNOWN);
    tapped = MAX(tapped - 1, 0);
    hold_next(before);
}

static void toggle_pause(void)
{
    song_pause(song_state() == SONG_PLAYING);
}

/* ---- drawing ---- */

static void draw(void)
{
    bool is_paused = song_state() == SONG_PAUSED;
    struct rect panel = panel_draw(1, ui_tr(LYRICS_TAP_ALONG),
                                   ui_tr(is_paused ? LYRICS_PAUSED
                                                   : LYRICS_TAP_AS_IT_STARTS),
                                   ui_tr(LYRICS_NOW),
                                   ui_tr(is_paused ? LYRICS_PLAY
                                                   : LANG_PAUSE));
#if UI_TOUCH
    struct rect row = rect_cut_top(&panel, ui_metrics.button);
    bool mirrored = ui_mirror_pause();  /* as the buttons of the controls */

    ui_icon_button(rect_cut_left(&row, row.h), UI_ICON_UNDO, UI_SECONDARY,
                   ID_BACK);
    ui_icon_button(rect_cut_right(&row, row.h),
                   is_paused ? UI_ICON_PLAY : UI_ICON_PAUSE, UI_SECONDARY,
                   ID_PAUSE);
    ui_button(rect_inset(row, ui_metrics.gap, 0), ui_tr(LYRICS_NOW),
              UI_PRIMARY, ID_NOW);
    ui_mirror_resume(mirrored);
#else
    (void)panel;
#endif
}

/* ---- */

static void tick(void)
{
    if (song_update()) {
        close_screen();
        loader_start();                 /* the next song's */
        return;
    }
    if (!lyrics_song_plays()) {
        close_screen();
        return;
    }
    view_set_time(song_position(), song_state() == SONG_PLAYING);
    ui_set_tick_rate(view_tick_rate());
}

static bool event(const struct ui_event *event)
{
    ui_set_tick_rate(30);               /* until tick() finds it at rest */
    if (event->type == ui_onward_key()) {
        toggle_pause();
        return true;
    }
    if (event->type == ui_backward_key() || event->type == UI_KEY_BACK) {
        close_screen();
        return true;
    }
    switch (event->type) {
    case UI_TOUCH_DOWN:                 /* not when the finger lifts */
        if (event->target == ID_NOW)
            tap(TAP_LATE);
        return false;
    case UI_ACTIVATE:
        if (event->target == ID_BACK)
            step_back();
        else if (event->target == ID_PAUSE)
            toggle_pause();
        return true;
    case UI_KEY_DOWN:
        if (event->repeat == 0)
            tap(TAP_LATE);
        return true;
    case UI_KEY_SELECT:
        tap(SELECT_LATE);
        return true;
    case UI_KEY_UP:
        step_back();
        return true;
    default:
        return false;
    }
}

static void enter(void)
{
    view_open(panel_lyrics_area(1));
    hold_next(next);
    song_pause(false);
}

/* false: the user went back */
static bool choose_start(void)
{
    const char *starts[] = { ui_tr(LYRICS_FROM_BEGINNING),
                             ui_tr(LYRICS_FROM_HERE) };
    int first = lyrics_next_sung(&lyrics, -1, 1);
    int here = lyrics_line_at(&lyrics, song_position());
    int chosen = was_plain ? 0 : ui_choose(ui_tr(LYRICS_TAP_ALONG), starts, 2,
                                           0);

    next = first;
    if (chosen == 0)
        song_seek(0);
    else if (here >= 0 && lyrics_next_sung(&lyrics, here, 1) >= 0)
        next = lyrics_next_sung(&lyrics, here, 1);
    return chosen >= 0 && first >= 0;
}

static void forget_times(void)
{
    lyrics.is_timed = true;             /* for the view: one line is on */
    for (int i = 0; i < lyrics.count; i++)
        lyrics.lines[i].time = TIME_UNKNOWN;
}

void tap_open(void)
{
    static const struct ui_screen tap_screen = {
        .name = "tap", .enter = enter, .draw = draw, .event = event,
        .tick = tick, .tick_hz = 30, .keep_awake = true,
    };

    was_plain = !lyrics.is_timed;
    if (was_plain && lyrics.is_full) {
        ui_toast(ui_tr(LYRICS_TOO_LONG_TO_TIME));
        return;
    }
    if (!choose_start())
        return;
    if (was_plain)
        forget_times();
    is_open = true;
    tapped = 0;
    end = song.length;
    ui_push(&tap_screen);
}
