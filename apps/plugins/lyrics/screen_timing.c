/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Timing: when the lyrics come, for the whole song or for one line, set by
 * ear while it plays. Text without times has a speed instead. */
#include "lyrics_app.h"
#include "loader.h"
#include "panel.h"
#include "save.h"
#include "view.h"

#define TIME_STEP       100             /* ms */
#define SPEED_STEP      5               /* percent */
#define SLOWEST         25
#define FASTEST         400
#define MAX_LATER       60000
#define HEAR_BEFORE     2000            /* ms before a line that was moved */

enum { ID_LESS = 1, ID_MORE, ID_SCOPE };

enum scope { SCOPE_SONG, SCOPE_LINE, SCOPES };
static const ui_text_id scope_names[SCOPES] = {
    LYRICS_WHOLE_SONG, LYRICS_THIS_LINE,
};
static const struct { ui_text_id same, later, sooner; } scope_texts[SCOPES] = {
    { LYRICS_SONG_UNCHANGED, LYRICS_SONG_LATER, LYRICS_SONG_SOONER },
    { LYRICS_LINE_UNCHANGED, LYRICS_LINE_LATER, LYRICS_LINE_SOONER },
};

static bool is_open;
static enum scope scope;
static int later;                       /* the whole song, ms */
static int line;                        /* SCOPE_LINE: which one */
static int line_later;                  /* it was moved by, ms */
static bool line_changed;               /* this or another one */

static int button_rows(void)
{
    return lyrics.is_timed ? 2 : 1;
}

/* ---- */

/* The line and the ones sung with it, but not past its neighbours */
static void move_line(int by)
{
    int end = lyrics_following(&lyrics, line);
    int32_t earliest = line > 0 ? lyrics.lines[line - 1].time : 0;
    int32_t latest = end < lyrics.count ? lyrics.lines[end].time
                                        : song.length;
    int32_t before = lyrics.lines[line].time;
    int32_t time = ui_clamp(before + by, earliest, latest);

    for (int i = line; i < end; i++)
        lyrics.lines[i].time = time;
    line_later += time - before;
    line_changed = line_changed || time != before;
    song_seek(time - HEAR_BEFORE);      /* how is it now? */
}

static void change(int direction)
{
    if (!lyrics.is_timed)
        view_set_speed(ui_clamp(view_speed() + direction * SPEED_STEP, SLOWEST,
                                FASTEST));
    else if (scope == SCOPE_LINE)
        move_line(direction * TIME_STEP);
    else
        later = ui_clamp(later + direction * TIME_STEP, -MAX_LATER, MAX_LATER);
}

static void set_scope(enum scope new_scope)
{
    int current = view_current_line();

    if (current >= 0 && lyrics.lines[current].kind != LINE_SUNG)
        current = lyrics_next_sung(&lyrics, current, 1);
    if (current < 0)
        return;
    scope = new_scope;
    line = current;
    line_later = 0;
    view_point_out(scope == SCOPE_LINE ? line : -1);
    ui_redraw();                        /* the panel too, not only the words */
}

static bool has_changes(void)
{
    return is_open && (later != 0 || line_changed);
}

void timing_abandon(void)
{
    if (has_changes() && !save_replaces_another())
        save_lyrics(later);
    is_open = false;
}

static void close_screen(void)
{
    if (has_changes())
        save_lyrics_asking(later);
    is_open = false;
    ui_pop();
}

/* ---- drawing ---- */

static void write_moved_by(char *text, size_t size, int amount, int tenths)
{
    char seconds[8];

    rb->snprintf(seconds, sizeof(seconds), "%c%d.%d", amount > 0 ? '+' : '-',
                 tenths / 10, tenths % 10);
    ui_number_signs(seconds);
    rb->snprintf(text, size, ui_tr(LYRICS_MOVED_BY), seconds);
}

static void describe(char *text, size_t size)
{
    int amount = scope == SCOPE_LINE ? line_later : later;
    int tenths = abs(amount) / 100;
    char seconds[8];

    rb->snprintf(seconds, sizeof(seconds), "%d.%d", tenths / 10, tenths % 10);
    ui_number_signs(seconds);
    if (!lyrics.is_timed)
        rb->snprintf(text, size, ui_tr(LYRICS_SPEED_IS), view_speed());
    else if (amount == 0 && ui_has_few_lines() && !ui_is_read())
        rb->strlcpy(text, ui_tr(scope_names[scope]), size);
    else if (amount == 0)
        rb->strlcpy(text, ui_tr(scope_texts[scope].same), size);
    else if (ui_has_few_lines() && !ui_is_read())
        write_moved_by(text, size, amount, tenths);
    else
        rb->snprintf(text, size, ui_tr(amount > 0 ? scope_texts[scope].later
                                                  : scope_texts[scope].sooner),
                     seconds);
}

static void draw(void)
{
    char text[64];
    const char *select_hint = !lyrics.is_timed ? NULL
                              : ui_tr(scope_names[!scope]);
    struct rect panel;

    describe(text, sizeof(text));
    panel = panel_draw(button_rows(), ui_tr(lyrics.is_timed ? LYRICS_TIMING
                                                            : LYRICS_SPEED),
                       text, select_hint, NULL);
#if UI_TOUCH
    struct rect row = rect_cut_top(&panel, ui_metrics.button);
    int less = lyrics.is_timed ? LYRICS_SOONER : LYRICS_SLOWER;
    int more = lyrics.is_timed ? LYRICS_LATER : LYRICS_FASTER;

    ui_buttons_in(row,
                  (struct ui_choice){ ui_tr(less), UI_SECONDARY, ID_LESS },
                  (struct ui_choice){ ui_tr(more), UI_SECONDARY, ID_MORE });
    if (lyrics.is_timed) {
        const char *names[SCOPES];

        ui_tr_all(names, scope_names, SCOPES);
        rect_cut_top(&panel, ui_metrics.gap);
        ui_segments(rect_cut_top(&panel, ui_metrics.button), names, SCOPES,
                    scope, ID_SCOPE);
    }
#else
    (void)panel;
#endif
}

/* ---- */

static void tick(void)
{
    if (song_update()) {
        /* these times are the last song's */
        close_screen();
        loader_start();
        return;
    }
    if (!lyrics_song_plays()) {
        close_screen();
        return;
    }
    view_set_time(song_position() - later, song_state() == SONG_PLAYING);
}

static bool activate(int target)
{
    if (target == ID_LESS || target == ID_MORE)
        change(target == ID_MORE ? 1 : -1);
    else
        set_scope(target - ID_SCOPE);
    return true;
}

static bool event(const struct ui_event *event)
{
    if (event->type == ui_backward_key() || event->type == UI_KEY_BACK) {
        close_screen();
        return true;
    }
    switch (event->type) {
    case UI_ACTIVATE:
        return activate(event->target);
    case UI_KEY_UP:
        change(1);
        return true;
    case UI_KEY_DOWN:
        change(-1);
        return true;
    case UI_KEY_SELECT:
        if (UI_TOUCH || !lyrics.is_timed)
            return false;
        set_scope(!scope);
        return true;
    default:
        return false;
    }
}

static void enter(void)
{
    view_open(panel_lyrics_area(button_rows()));
}

void timing_open(void)
{
    static const struct ui_screen timing_screen = {
        .name = "timing", .enter = enter, .draw = draw, .event = event,
        .tick = tick, .tick_hz = 20, .keep_awake = true,
    };

    is_open = true;
    scope = SCOPE_SONG;
    later = 0;
    line_changed = false;
    ui_push(&timing_screen);
}
