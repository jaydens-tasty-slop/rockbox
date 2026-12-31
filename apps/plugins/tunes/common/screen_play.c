/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The song that plays: its notes, its channels, its time. */
#include "app.h"
#include "folder.h"
#include "options.h"
#include "player.h"
#include "strip.h"
#include "lib/ui/ui_mirror.h"

#define FRAMES_A_SECOND 25
#define SEEK_DELAY      (HZ / 4)        /* the slider rests before it seeks */
#define SEEK_STEPS      40              /* from one end to the other */

enum { ID_PREVIOUS = 1, ID_PLAY, ID_NEXT, ID_SEEK, ID_CHANNEL = 100 };

struct layout {
    struct rect view, time, seek, transport;
    struct channel_strip strip;
};

static struct ui_slider seek_slider = { .id = ID_SEEK, .step = 1 };
static long seek_tick;                  /* the slider's last move */
static bool is_seeking;
static struct moment shown;             /* what the screen shows */

/* ---- places: the same in every language, so with mirroring paused ---- */

static struct layout place_all(struct rect area)
{
    const struct format *format = app_format();
    struct layout layout;
    int text = ui_metrics.text, gap = UI_SMALL ? 2 : ui_metrics.gap;

    layout.transport = UI_TOUCH ? ui_cut_buttons(&area)
                                : rect_cut_bottom(&area, text + 8);
    rect_cut_bottom(&area, gap);
    struct rect times = rect_cut_bottom(&area, UI_TOUCH ? text * 3 / 2
                                                        : text + 2);
    int time_width = ui_text_width("00:00") + 4;
    layout.time = rect_cut_left(&times, time_width);
    rect_cut_right(&times, time_width);
    layout.seek = times;
    rect_cut_bottom(&area, gap);

    /* the picture may come closer to the edges */
    area = rect_inset(area, -ui_metrics.margin / 2, 0);
    int height = UI_TOUCH ? MAX(ui_metrics.target * 3 / 4, text + 8)
                          : text + 6;
    if (format->strip_on_top) {         /* the channels go on in the view */
        int touch_height = area.h;

        layout.strip = strip_place(format, rect_cut_top(&area, height),
                                   touch_height);
        rect_cut_top(&area, 2);
    } else {
        layout.strip = strip_place(format, rect_cut_bottom(&area, height),
                                   height);
        rect_cut_bottom(&area, 2);
    }
    layout.view = area;
    return layout;
}

static struct layout present_layout(void)
{
    struct rect area = ui_screen_area();

    rect_cut_top(&area, ui_metrics.header);
    return place_all(area);
}

/* ---- drawing ---- */

static void draw_times(const struct layout *layout)
{
    struct rect right = layout->time;
    long length = player_song()->length / 1000;
    long time = is_seeking ? seek_slider.value : shown.time / 1000;
    char text[16];

    ui_format_seconds(text, sizeof(text), time);
    if (ui_is_read()) {                 /* not the slider's seconds */
        ui_target(layout->seek, ID_SEEK);
        ui_spoken(layout->seek, text);
    }
    ui_text(layout->time, text, ui_colors.text, UI_LEFT);
    if (!length)
        return;
    right.x = rect_right(layout->seek);
    ui_format_seconds(text, sizeof(text), length);
    ui_text(right, text, ui_colors.text_dim, UI_RIGHT);

    seek_slider.max = length;
    seek_slider.step = MAX(length / SEEK_STEPS, 1);
    if (!is_seeking)
        seek_slider.value = MIN(time, length);
    if (!ui_is_read())
        ui_slider(layout->seek, &seek_slider);
}

static void draw_transport(struct rect row)
{
    static const enum ui_icon icons[] = {
        UI_ICON_PREVIOUS, UI_ICON_PLAY, UI_ICON_NEXT,
    };

    for (int i = 0; i < 3; i++) {
        bool is_play = ID_PREVIOUS + i == ID_PLAY;
        enum ui_icon icon = is_play && player_is_playing() ? UI_ICON_PAUSE
                                                           : icons[i];

        ui_icon_button(rect_column(row, i, 3, ui_metrics.gap), icon,
                       is_play ? UI_PRIMARY : UI_SECONDARY, ID_PREVIOUS + i);
    }
}

static void draw_song(const struct layout *layout)
{
    const struct format *format = app_format();
    struct rect previous = ui_clip(layout->view);

    if (ui_visible(layout->view) && !ui_is_read())
        format->draw_view(layout->view, &layout->strip, &shown);
    ui_clip_restore(previous);
    strip_draw(format, &layout->strip, &shown, ID_CHANNEL);
    draw_times(layout);
}

/* No song: why, and what to do */
static void draw_problem(struct rect area)
{
    const char *name = folder_count() ? folder_name(folder_present()) : NULL;

    if (app_is_opening()) {
        ui_message(area, UI_ICON_NOTE, ui_tr(TUNES_OPENING), name);
        return;
    }
    if (name && app_problem() && ui_has_few_lines())
        ui_message(area, UI_ICON_NOTE, ui_tr(app_problem()), name);
    else if (name)
        ui_message(area, UI_ICON_NOTE, name, ui_tr(app_problem()));
    else
        ui_message(area, UI_ICON_NOTE, ui_tr(TUNES_NO_SONG_YET),
                   ui_tr(app_format()->choose_file));
}

static void play_draw(void)
{
    struct rect area = ui_screen_area();
    bool has_song = player_has_song(), mirrored;

    ui_header(&area, has_song ? player_song()->title
                              : ui_tr(app_format()->title), true);
    mirrored = ui_mirror_pause();
    struct layout layout = place_all(area);
    if (has_song)
        draw_song(&layout);
    else {
        area.h = layout.transport.y - area.y;
        draw_problem(area);
    }
    draw_transport(layout.transport);
    ui_mirror_resume(mirrored);
}

/* ---- as it plays ---- */

void play_show_present(void)
{
    shown = player_moment();
    ui_redraw();
}

static void redraw_time(const struct layout *layout)
{
    ui_redraw_rect((struct rect){ layout->time.x, layout->time.y,
                                  layout->time.w + layout->seek.w,
                                  layout->time.h });
}

static void redraw_changes(const struct moment *now)
{
    struct layout layout = present_layout();
    struct moment before = shown;

    shown = *now;
    if (app_format()->view_changed(&before, now))
        ui_redraw_rect(layout.view);
    for (int i = 0; i < layout.strip.visible; i++) {
        int channel = layout.strip.first + i;

        if (before.levels[channel] != now->levels[channel])
            ui_redraw_rect(strip_cell(&layout.strip, channel));
    }
    if (before.time / 1000 != now->time / 1000)
        redraw_time(&layout);
}

static void seek_when_settled(void)
{
    if (!is_seeking || TIME_BEFORE(*rb->current_tick, seek_tick + SEEK_DELAY))
        return;
    is_seeking = false;
    player_seek(seek_slider.value * 1000L);
    play_show_present();
}

/* The sound comes first: nothing is drawn while it is short */
static void play_tick(void)
{
    struct moment now;
    bool mirrored;

    seek_when_settled();
    if (!player_has_song() || !player_is_ahead() ||
        !rb->is_backlight_on(true))
        return;
    now = player_moment();
    mirrored = ui_mirror_pause();
    redraw_changes(&now);
    ui_mirror_resume(mirrored);
}

/* ---- events ---- */

static void toggle_play(void)
{
    if (player_has_song())
        player_play(!player_is_playing());
    ui_log("playing %d", player_is_playing());
}

static bool activate(int target)
{
    if (target >= ID_CHANNEL)
        player_toggle_mute(target - ID_CHANNEL);
    else if (target == ID_PLAY)
        toggle_play();
    else if (target == ID_PREVIOUS)
        app_step(-1);
    else if (target == ID_NEXT)
        app_step(1);
    else
        return false;
    return true;
}

static bool seek_event(const struct ui_event *event)
{
    int before = seek_slider.value;

    if (!player_has_song() || !ui_slider_event(&seek_slider, event))
        return false;
    if (seek_slider.value != before || is_seeking) {
        is_seeking = true;
        seek_tick = *rb->current_tick;
    }
    return true;
}

static bool play_event(const struct ui_event *event)
{
    if (seek_event(event) || strip_event(event, ID_CHANNEL))
        return true;
    switch (event->type) {
    case UI_ACTIVATE:
        return activate(event->target);
    case UI_ACTIVATE_LONG:
    case UI_KEY_SELECT_LONG:
        if (event->target < ID_CHANNEL)
            return false;
        player_toggle_solo(event->target - ID_CHANNEL);
        return true;
    case UI_KEY_SELECT:
        if (ui_is_focused(ui_focus()))
            return false;
        toggle_play();                  /* a player's own Play key */
        return true;
    case UI_KEY_MENU:
        app_menu();
        return true;
    default:
        return false;
    }
}

static bool play_owns_drag(int x, int y)
{
    return strip_owns_drag(x, y);
}

static void play_enter(void)
{
    is_seeking = false;
    if (!ui_focus())
        ui_set_focus(ID_PLAY);
    shown = player_moment();
}

const struct ui_screen play_screen = {
    .name = "play", .enter = play_enter, .draw = play_draw,
    .event = play_event, .owns_drag = play_owns_drag,
    .tick = play_tick, .tick_hz = FRAMES_A_SECOND,
};
