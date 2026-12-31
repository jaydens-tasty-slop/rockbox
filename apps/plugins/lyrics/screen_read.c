/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The lyrics to read while no song plays. */
#include "lyrics_app.h"
#include "loader.h"
#include "view.h"

#define ROWS_FOR_A_KEY 3

enum { ID_PLAY = 1 };

static int notice;                      /* a text in place of the lyrics, until
                                         * a key or a touch; 0: none */
static bool has_song;                   /* to go back to */

static struct rect content_area(void)
{
    struct rect area = ui_screen_area();

    rect_cut_top(&area, ui_metrics.header + ui_metrics.gap);
    ui_cut_key_hint(&area);
    if (UI_TOUCH) {
        ui_cut_buttons(&area);
        rect_cut_bottom(&area, ui_metrics.gap);
    }
    return area;
}

/* ---- drawing ---- */

static void draw(void)
{
    struct rect area = ui_screen_area();
    const char *play = ui_tr(lyrics_play_label);

    ui_header(&area, song.path[0] ? song.title : ui_tr(LYRICS_NAME), true);
    ui_key_hint(&area, notice ? "OK" : has_song ? play : NULL, NULL);
#if UI_TOUCH
    struct rect button = ui_cut_buttons(&area);
    if (has_song)
        ui_button(rect_centered(button, button.w * 2 / 3, button.h), play,
                  UI_PRIMARY, ID_PLAY);
#endif
    if (notice)
        ui_message(content_area(), UI_ICON_NOTE, ui_tr(LYRICS_TO_READ),
                   ui_tr(notice));
    else if (loader_state() == LOADING_DONE)
        view_draw();
    else
        lyrics_draw_missing(content_area());
}

/* ---- */

static void show_lyrics(void)
{
    if (loader_state() != LOADING_DONE)
        return;
    view_open_to_read(content_area());
    if (lyrics.is_full)
        ui_toast(ui_tr(LYRICS_CUT_OFF));
}

static void enter(void)
{
    has_song = song_can_resume();
    show_lyrics();
    notice = lyrics_first_notice();
}

static void tick(void)
{
    if (lyrics_song_plays()) {
        lyrics_follow();
        return;
    }
    if (loader_step()) {
        show_lyrics();
        ui_redraw();
    }
    view_set_time(0, false);
    ui_set_tick_rate(loader_state() == LOADING || view_tick_rate() > 20
                     ? 30 : 0);
}

/* ---- events ---- */

static void open_menu(void)
{
    lyrics_menu(NULL, 0);
    show_lyrics();
}

static bool touch_event(const struct ui_event *event)
{
    static int last_y;

    if (event->type == UI_TOUCH_DRAG)
        view_scroll(last_y - event->y);
    else if (event->type == UI_TOUCH_UP)
        view_fling(event->velocity_y);
    last_y = event->y;
    return event->type != UI_TOUCH_TAP;
}

static bool event(const struct ui_event *event)
{
    ui_set_tick_rate(30);               /* until tick() finds it at rest */
    if (notice && event->type != UI_KEY_BACK &&
        event->type != ui_backward_key()) {
        notice = 0;
        return true;
    }
    switch (event->type) {
    case UI_KEY_UP:
        view_scroll_rows(-ROWS_FOR_A_KEY);
        return true;
    case UI_KEY_DOWN:
        view_scroll_rows(ROWS_FOR_A_KEY);
        return true;
    case UI_KEY_SELECT:
    case UI_ACTIVATE:
        if (has_song)
            lyrics_play();
        return true;
    case UI_KEY_MENU:
        open_menu();
        return true;
    case UI_TOUCH_DOWN:
    case UI_TOUCH_DRAG:
    case UI_TOUCH_UP:
    case UI_TOUCH_TAP:
        return touch_event(event);
    default:
        return false;
    }
}

const struct ui_screen read_screen = {
    .name = "read", .enter = enter, .draw = draw, .event = event,
    .tick = tick, .tick_hz = 30,
};
