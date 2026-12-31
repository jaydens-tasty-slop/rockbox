/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The picture: times, waves, the marker, and the whole recording below. */
#include "app.h"
#include "playing.h"
#include "plot.h"
#include "recording.h"
#include "saved.h"
#include "texts.h"

enum { ID_FURTHER = 1, ID_PLAY, ID_CLOSER, ID_LANES };

#define READ_HZ       20
#define READ_TICKS    (HZ * 3 / 100)    /* of the 5 between two reads */
#define PLAY_HZ       10
#define DOUBLE_TAP    (HZ / 2)
#define DOUBLE_NEAR   (UI_SMALL ? 12 : 30)      /* px */
#define DOUBLE_STEPS  2                         /* of zoom */
#define NOT_ON_SCREEN (-1)

static struct view view;
static bool is_ready;
static bool is_reading;
static int playhead = NOT_ON_SCREEN;            /* a column */

/* What the finger moves, and from where */
static enum { GRIP_NOTHING, GRIP_WAVES, GRIP_WHOLE } grip;
static uint32_t grip_first;

static struct { long at; int x; } last_tap;

/* ---- layout ---- */

struct layout { struct rect times, waves, info, whole, buttons; };

static int info_lines(void)
{
    return UI_SMALL ? 1 : 2;
}

static struct layout lay_out(void)
{
    struct layout layout;
    struct rect area = ui_screen_area();
    int gap = UI_SMALL ? 2 : ui_metrics.gap;

    rect_cut_top(&area, ui_metrics.header);
    ui_cut_key_hint(&area);
    layout.buttons = UI_TOUCH ? ui_cut_buttons(&area)
                              : rect_cut_bottom(&area, 0);
    rect_cut_bottom(&area, gap);
    layout.whole = rect_cut_bottom(&area, UI_SMALL ? 16 : 26);
    rect_cut_bottom(&area, gap);
    layout.info = rect_cut_bottom(&area, info_lines() * ui_metrics.text);
    rect_cut_bottom(&area, UI_SMALL ? 1 : gap / 2);
    layout.times = rect_cut_top(&area, ui_metrics.text + (UI_SMALL ? 2 : 4));
    layout.waves = area;
    return layout;
}

static int lanes(void)
{
    return recording.wave.channels > 1 && !saved.mixed ? 2 : 1;
}

/* ---- drawing ---- */

static void draw_line(struct rect r, int64_t column, ui_color color)
{
    int width = UI_SMALL ? 1 : 2;

    if (column >= 0 && column < view.width)
        ui_fill(rect_intersection(r, (struct rect){ r.x + column, r.y, width,
                                                    r.h }), color);
}

/* The whole recording, and a frame around what shows of it */
static void draw_whole(struct rect r)
{
    const struct overview *whole = recording_whole();
    uint64_t scale = whole->scale;
    int left = (uint64_t)view.first * view.scale / scale;
    int width = (uint64_t)view.width * view.scale / scale;

    plot_waves(r, whole);
    draw_line(r, view.marker / whole->scale, ui_colors.text);
    if (view.zoom == 0)
        return;
    width = MAX(width, UI_SMALL ? 5 : 8);
    left = MIN(left, r.w - width);
    ui_outline_round((struct rect){ r.x + left, r.y, width, r.h }, 2,
                     UI_SMALL ? 1 : 2, ui_colors.text);
}

static void describe_reading(char *text)
{
    const struct overview *shown = recording_shown();

    if (is_reading)
        rb->snprintf(text, TEXT_SIZE, ui_tr(WAVEVIEW_READ),
                     overview_percent(shown, &recording.wave));
    else
        rb->strlcpy(text, overview_is_exact(shown, &recording.wave)
                          ? "" : ui_tr(WAVEVIEW_SAMPLED), TEXT_SIZE);
}

/* With few lines tenths of a second do, and the level's peak */
static void draw_short_info(struct rect r)
{
    int64_t x = view_x(&view, view.marker);
    char time[TEXT_SIZE], level[TEXT_SIZE] = "";

    text_time(time, wave_milliseconds(&recording.wave, view.marker), 1);
    if (x >= 0 && x < view.width)
        text_level(level, column_peak(&recording_shown()->columns[x],
                                      lanes()));
    ui_text_pair(r, time, ui_colors.text, level, ui_colors.text);
}

/* The marker's time, and the levels in its column */
static void draw_info(struct rect r)
{
    if (ui_has_few_lines()) {
        draw_short_info(rect_cut_top(&r, ui_metrics.text));
        return;
    }

    struct rect top = rect_cut_top(&r, ui_metrics.text);
    int64_t x = view_x(&view, view.marker);
    char text[TEXT_SIZE], line[TEXT_SIZE + 24];

    text_time(text, wave_milliseconds(&recording.wave, view.marker), 3);
    ui_text(top, text, ui_colors.text, UI_LEFT);
    rect_cut_left(&top, ui_text_width(text));
    if (x >= 0 && x < view.width) {
        const struct column *column = &recording_shown()->columns[x];
        text_level(text, column_peak(column, lanes()));
        rb->snprintf(line, sizeof(line), ui_tr(WAVEVIEW_PEAK), text);
        if (UI_SMALL || ui_text_width(line) > top.w)
            rb->strcpy(line, text);
        ui_text(top, line, ui_colors.text, UI_RIGHT);
        text_level(text, MAX(column_average(column, 0), lanes() > 1 ?
                             column_average(column, 1) : 0));
        rb->snprintf(line, sizeof(line), ui_tr(WAVEVIEW_AVERAGE), text);
    } else
        line[0] = '\0';
    describe_reading(text);
    if (!UI_SMALL)
        ui_text_pair(r, text, ui_colors.text_dim, line, ui_colors.text_dim);
}

static void draw_buttons(struct rect r)
{
    int gap = ui_metrics.gap, count = recording.wave.channels > 1 ? 4 : 3;

    ui_icon_button(rect_column(r, 0, count, gap), UI_ICON_MINUS,
                   UI_SECONDARY, ID_FURTHER);
    ui_icon_button(rect_column(r, 1, count, gap),
                   playing_state() == PLAY_ON ? UI_ICON_PAUSE : UI_ICON_PLAY,
                   UI_PRIMARY, ID_PLAY);
    ui_icon_button(rect_column(r, 2, count, gap), UI_ICON_PLUS,
                   UI_SECONDARY, ID_CLOSER);
    if (count > 3)
        ui_button(rect_column(r, 3, count, gap),
                  saved.mixed ? ui_tr(WAVEVIEW_MIX) : "L R", UI_SECONDARY,
                  ID_LANES);
}

static void draw_problem(struct rect area)
{
    static const ui_text_id reasons[] = {
        [WAVE_IS_OTHER] = WAVEVIEW_IS_OTHER,
        [WAVE_IS_PACKED] = WAVEVIEW_IS_PACKED,
        [WAVE_IS_EMPTY] = WAVEVIEW_IS_EMPTY,
    };

    if (!recording.path[0])
        ui_message(area, UI_ICON_FILE, ui_tr(WAVEVIEW_NO_RECORDING),
                   ui_tr(WAVEVIEW_HOW_TO_OPEN));
    else
        ui_message(area, UI_ICON_FILE, ui_tr(WAVEVIEW_NOTHING_TO_SHOW),
                   ui_tr(reasons[recording.status]));
}

static void draw(void)
{
    struct rect area = ui_screen_area();
    struct layout layout = lay_out();
    bool mirrored;

    ui_header(&area, is_ready ? recording.name : ui_tr(WAVEVIEW_NAME), true);
    if (!is_ready) {
        draw_problem(area);
        return;
    }
    ui_key_hint(&area, ui_tr(playing_state() == PLAY_ON ? LANG_PAUSE
                                                        : WAVEVIEW_PLAY),
                ui_tr(WAVEVIEW_MOVE));
    mirrored = ui_mirror_pause();       /* time runs to the right */
    plot_times(layout.times, &view, &recording.wave);
    plot_waves(layout.waves, recording_shown());
    if (playing_state() == PLAY_ON)
        draw_line(layout.waves, playhead, ui_colors.positive);
    draw_line(layout.waves, view_x(&view, view.marker), ui_colors.text);
    ui_mirror_resume(mirrored);
    draw_info(layout.info);
    ui_mirror_pause();
    draw_whole(layout.whole);
    if (UI_TOUCH)
        draw_buttons(layout.buttons);
    ui_mirror_resume(mirrored);
}

/* ---- what goes on by itself ---- */

static void show_view(void)
{
    recording_show(&view, lanes());
    ui_set_tick_rate(READ_HZ);
}

static void redraw_columns(struct rect r, int first, int last)
{
    /* one more: columns reach to the one before, and lines are two wide */
    ui_redraw_rect(rect_intersection(r, (struct rect){
        r.x + first, r.y, last - first + 2, r.h }));
}

static void read_more(void)
{
    struct layout layout = lay_out();
    bool was_reading = is_reading;
    struct news news;

    is_reading = recording_read(READ_TICKS, &news);
    if (news.shown.first <= news.shown.last) {
        redraw_columns(layout.waves, news.shown.first, news.shown.last);
        ui_redraw_rect(layout.info);
    }
    if (news.whole)
        ui_redraw_rect(layout.whole);
    if (is_reading != was_reading)
        ui_redraw_rect(layout.info);
}

/* Turn the page when the music leaves the picture on the right */
static bool follow_music(int64_t column)
{
    if (playhead == NOT_ON_SCREEN || column < view.width ||
        column > view.width + view.width / 4 || grip != GRIP_NOTHING)
        return false;
    view_scroll_to(&view, &recording.wave, view.first + column);
    playhead = view_x(&view, wave_frame_at(&recording.wave,
                                           playing_position()));
    show_view();
    ui_redraw();
    return true;
}

static void move_playhead(void)
{
    struct rect waves = lay_out().waves;
    int64_t column = view_x(&view, wave_frame_at(&recording.wave,
                                                 playing_position()));

    if (follow_music(column))
        return;
    if (column < 0 || column >= view.width)
        column = NOT_ON_SCREEN;
    if (column == playhead)
        return;
    if (playhead != NOT_ON_SCREEN)
        redraw_columns(waves, playhead, playhead);
    if (column != NOT_ON_SCREEN)
        redraw_columns(waves, column, column);
    playhead = column;
}

static void tick(void)
{
    static enum play_state before;
    enum play_state state = playing_state();

    if (!is_ready)
        return;
    if (state != before)
        ui_redraw();
    before = state;
    read_more();
    if (state == PLAY_ON)
        move_playhead();
    else
        playhead = NOT_ON_SCREEN;
    ui_set_tick_rate(is_reading ? READ_HZ : state == PLAY_ON ? PLAY_HZ : 1);
}

static void enter(void)
{
    if (recording.status != WAVE_OK || !recording.path[0])
        return;
    if (!is_ready) {
        int width = MIN(lay_out().waves.w, OVERVIEW_COLUMNS);
        view_reset(&view, &recording.wave, width);
        recording_fit(width);
        is_ready = is_reading = true;
        ui_set_focus(ID_PLAY);
        if (!UI_TOUCH)
            ui_toast(ui_tr(WAVEVIEW_ZOOM_HINT));
    }
    grip = GRIP_NOTHING;
    show_view();
}

/* ---- commands ---- */

static void zoom(int steps, int x)
{
    view_zoom(&view, &recording.wave, steps, x);
    show_view();
}

/* Around the marker if it shows, else around the middle */
static void zoom_at_marker(int steps)
{
    int64_t x = view_x(&view, view.marker);

    zoom(steps, x >= 0 && x < view.width ? x : view.width / 2);
}

static void play_or_pause(void)
{
    const struct wave *wave = &recording.wave;

    if (playing_state() == PLAY_ON) {
        playing_pause();
        view.marker = wave_frame_at(wave, playing_position());
        view_show_marker(&view, wave);
        show_view();
    } else {
        view_show_marker(&view, wave);
        show_view();
        if (playing_start(wave_milliseconds(wave, view.marker)))
            app_leave_to_play();
    }
    ui_set_tick_rate(READ_HZ);
}

static void switch_lanes(void)
{
    saved.mixed = !saved.mixed;
    show_view();
}

static void open_menu(void)
{
    enum { MENU_DETAILS, MENU_ALL, MENU_LANES };
    const char *entries[] = {
        [MENU_DETAILS] = ui_tr(WAVEVIEW_FILE_DETAILS),
        [MENU_ALL] = ui_tr(WAVEVIEW_SHOW_ALL),
        [MENU_LANES] = ui_tr(saved.mixed ? WAVEVIEW_SHOW_BOTH
                                         : WAVEVIEW_MERGE),
    };
    int count = !is_ready ? 0 : recording.wave.channels > 1 ? 3 : 2;

    switch (app_menu(entries, count)) {
    case MENU_DETAILS:
        ui_push(&details_screen);
        break;
    case MENU_ALL:
        zoom(-view.zoom, 0);
        break;
    case MENU_LANES:
        switch_lanes();
        break;
    }
    /* the menu may have started or stopped the music; another screen that
     * has come instead has no ticks */
    if (is_ready && ui_current() == &wave_screen)
        ui_set_tick_rate(READ_HZ);
}

/* ---- events ---- */

static void activate(int target)
{
    switch (target) {
    case ID_FURTHER:
        zoom_at_marker(-1);
        break;
    case ID_PLAY:
        play_or_pause();
        break;
    case ID_CLOSER:
        zoom_at_marker(1);
        break;
    case ID_LANES:
        switch_lanes();
        break;
    }
}

/* false: the marker is at the end where the key goes back, and stays there */
static bool move_marker(const struct ui_event *event)
{
    int columns = event->repeat < 8 ? 1 : event->repeat < 24 ? 3 : 8;
    uint32_t end = event->type == UI_KEY_LEFT ? 0
                                              : recording.wave.frames - 1;

    if (event->type == ui_backward_key() && view.marker == end)
        return event->repeat > 0;       /* held to here: don't leave */
    view_move_marker(&view, &recording.wave,
                     event->type == UI_KEY_LEFT ? -columns : columns);
    show_view();
    return true;
}

static bool zoom_key(const struct ui_event *event)
{
    if (event->repeat % 4 == 0)
        zoom_at_marker(event->type == UI_KEY_UP ? 1 : -1);
    return true;
}

static bool owns_drag(int x, int y)
{
    struct layout layout = lay_out();

    return is_ready && (rect_contains(layout.waves, x, y) ||
                        rect_contains(layout.whole, x, y));
}

static void take_hold(const struct ui_event *event)
{
    struct layout layout = lay_out();

    grip = rect_contains(layout.waves, event->x, event->y) ? GRIP_WAVES
         : rect_contains(layout.whole, event->x, event->y) ? GRIP_WHOLE
         : GRIP_NOTHING;
    grip_first = view.first;
}

/* The place in the strip comes to the middle of the picture */
static void show_place(int x)
{
    uint64_t frame = (uint64_t)MAX(x, 0) * recording_whole()->scale;

    view_scroll_to(&view, &recording.wave,
                   (int64_t)(frame / view.scale) - view.width / 2);
    if (view.zoom == 0)
        view.marker = MIN(frame, recording.wave.frames - 1);
    show_view();
}

static bool drag(const struct ui_event *event)
{
    int x = event->x - lay_out().waves.x;

    if (grip == GRIP_NOTHING)
        return false;
    if (grip == GRIP_WHOLE)
        show_place(x);
    else if (view.zoom == 0)            /* nowhere to go: move the marker */
        view.marker = view_frame(&view, &recording.wave, x);
    else {
        view_scroll_to(&view, &recording.wave,
                       (int64_t)grip_first - (event->x - event->start_x));
        show_view();
    }
    if (event->type == UI_TOUCH_UP)
        grip = GRIP_NOTHING;
    return true;
}

static void tap_waves(int x)
{
    long now = *rb->current_tick;
    bool is_double = TIME_BEFORE(now, last_tap.at + DOUBLE_TAP) &&
                     abs(x - last_tap.x) < DOUBLE_NEAR;

    last_tap.x = x;
    last_tap.at = is_double ? now - DOUBLE_TAP : now;
    if (is_double)
        zoom(DOUBLE_STEPS, x);
    else
        view.marker = view_frame(&view, &recording.wave, x);
}

static bool tap(const struct ui_event *event)
{
    int x = event->x - lay_out().waves.x;

    if (grip == GRIP_NOTHING)
        return false;
    if (grip == GRIP_WAVES)
        tap_waves(x);
    else
        show_place(x);
    grip = GRIP_NOTHING;
    return true;
}

static bool wave_event(const struct ui_event *event)
{
    switch (event->type) {
    case UI_ACTIVATE:
        activate(event->target);
        return true;
    case UI_KEY_SELECT:
        play_or_pause();
        return true;
    case UI_KEY_LEFT:
    case UI_KEY_RIGHT:
        return move_marker(event);
    case UI_KEY_UP:
    case UI_KEY_DOWN:
        return zoom_key(event);
    case UI_TOUCH_DOWN:
        take_hold(event);
        return false;
    case UI_TOUCH_DRAG:
    case UI_TOUCH_UP:
        return drag(event);
    case UI_TOUCH_TAP:
        return tap(event);
    default:
        return false;
    }
}

static bool event(const struct ui_event *event)
{
    if (event->type == UI_KEY_MENU) {
        open_menu();
        return true;
    }
    return is_ready && wave_event(event);
}

const struct ui_screen wave_screen = {
    .name = "wave", .enter = enter, .draw = draw, .event = event,
    .owns_drag = owns_drag, .tick = tick, .tick_hz = 0,
};
