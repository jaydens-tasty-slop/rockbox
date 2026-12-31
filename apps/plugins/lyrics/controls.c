/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "controls.h"
#include "song.h"
#include "plugintexts/lyrics.h"

#define VOLUME_TIME     (2 * HZ)
#define BAR_HEIGHT      (UI_TOUCH ? 24 : 4)

enum { ID_BAR = 200, ID_PREVIOUS, ID_PAUSE, ID_NEXT };

static bool hint_given, hint_shown;     /* once, in place of the artist */
static long volume_changed_at;
static bool volume_shown;
static int shown_second;

/* The song's bar, in seconds */
static struct ui_slider bar = { .step = 1, .id = ID_BAR };

static int top_height(void)
{
    return ui_metrics.header + (UI_TOUCH ? ui_metrics.gap : 0);
}

static int button_height(void)
{
    return UI_TOUCH ? ui_metrics.button : ui_metrics.text + 4;
}

static int bottom_height(void)
{
    int bar_row = MAX(BAR_HEIGHT, ui_metrics.text);

    return (UI_SMALL ? 1 : 2) * ui_metrics.text + bar_row + button_height() +
           3 * ui_metrics.gap + (UI_TOUCH ? ui_metrics.margin : 0) +
           ui_corner_rows();
}

struct rect controls_free_area(void)
{
    struct rect area = ui_screen_area();
    int top = top_height(), bottom = LCD_HEIGHT - bottom_height();

    area.y = top;
    area.h = bottom - top;
    return area;
}

struct ui_overlay controls = {
    .top_height = top_height, .bottom_height = bottom_height,
};

void controls_show(void)
{
    if (!ui_overlay_is_shown(&controls)) {
        hint_shown = !hint_given;
        hint_given = true;
        ui_set_focus(ID_PAUSE);
    }
    ui_overlay_show(&controls);
}

void controls_show_song(void)
{
    controls_show();
    hint_shown = false;
}

void controls_hide(void)
{
    ui_overlay_hide(&controls);
    bar.is_held = false;
}

void controls_change_volume(int step)
{
    rb->adjust_volume(step);
    volume_shown = true;
    volume_changed_at = *rb->current_tick;
    ui_overlay_keep(&controls);
}

/* ---- time ---- */

static void tick_volume(void)
{
    if (volume_shown &&
        TIME_AFTER(*rb->current_tick, volume_changed_at + VOLUME_TIME)) {
        volume_shown = false;
        ui_overlay_redraw(&controls);
    }
}

void controls_tick(void)
{
    int second = song_position() / 1000;

    if (bar.is_held || song_state() != SONG_PLAYING)
        ui_overlay_keep(&controls);
    ui_overlay_tick(&controls);
    if (!ui_overlay_is_shown(&controls))
        return;
    tick_volume();
    if (second != shown_second)
        ui_overlay_redraw(&controls);
    shown_second = second;
}

/* ---- drawing ---- */

static const char *second_line(void)
{
    static char volume[32];

    if (volume_shown) {
        int least = rb->sound_min(SOUND_VOLUME);
        int range = rb->sound_max(SOUND_VOLUME) - least;
        rb->snprintf(volume, sizeof(volume), ui_tr(LYRICS_VOLUME),
                     (rb->global_status->volume - least) * 100 / range);
        return volume;
    }
    if (hint_shown)
        return ui_tr(UI_TOUCH && ui_has_large_font() ? LYRICS_HINT_DRAG
                                                     : LYRICS_HINT_CONTROLS);
    return song.artist;
}

static void draw_song(struct rect *area)
{
    bool shows_both = !UI_SMALL;

    if (shows_both || !(volume_shown || hint_shown))
        ui_text(rect_cut_top(area, ui_metrics.text), song.title,
                ui_colors.text, UI_CENTER);
    if (shows_both || volume_shown || hint_shown)
        ui_text(rect_cut_top(area, ui_metrics.text), second_line(),
                ui_colors.text_dim, UI_CENTER);
}

/* The time, the bar and the song's length */
static void draw_bar(struct rect row)
{
    int seconds = song.length / 1000;
    int width = ui_text_width(seconds >= UI_AN_HOUR ? "0:00:00" : "00:00");
    char passed[12], length[12];

    bar.max = MAX(seconds, 1);
    if (!bar.is_held)
        bar.value = MIN(song_position() / 1000, bar.max);
    ui_format_seconds(passed, sizeof(passed), bar.value);
    ui_format_seconds(length, sizeof(length), seconds);
    ui_text(rect_cut_left(&row, width), passed, ui_colors.text_dim, UI_LEFT);
    ui_text(rect_cut_right(&row, width), length, ui_colors.text_dim,
            UI_RIGHT);
    row = rect_inset(row, ui_metrics.gap, 0);
#if UI_TOUCH
    ui_slider(row, &bar);
#else
    ui_progress(rect_centered(row, row.w, BAR_HEIGHT),
                bar.value * 1000 / bar.max, ui_colors.accent);
#endif
}

static void draw_buttons(struct rect row)
{
    static const struct { enum ui_icon icon; int id; } buttons[] = {
        { UI_ICON_PREVIOUS, ID_PREVIOUS }, { UI_ICON_PAUSE, ID_PAUSE },
        { UI_ICON_NEXT, ID_NEXT },
    };
    bool is_paused = song_state() == SONG_PAUSED;

    for (unsigned i = 0; i < ARRAYLEN(buttons); i++) {
        bool is_main = buttons[i].id == ID_PAUSE;
        ui_icon_button(rect_column(row, i, ARRAYLEN(buttons),
                                   ui_metrics.gap),
                       is_main && is_paused ? UI_ICON_PLAY : buttons[i].icon,
                       is_main ? UI_PRIMARY : UI_SECONDARY, buttons[i].id);
    }
}

void controls_draw(void)
{
    struct rect top, bottom;
    bool mirrored;

    if (!ui_overlay_draw(&controls, &top, &bottom))
        return;
    ui_header(&top, ui_tr(LYRICS_NAME), true);
    draw_song(&bottom);
    mirrored = ui_mirror_pause();       /* time runs to the right */
    draw_bar(rect_cut_top(&bottom, MAX(BAR_HEIGHT, ui_metrics.text)));
    rect_cut_top(&bottom, ui_metrics.gap);
    draw_buttons(rect_cut_top(&bottom, button_height()));
    ui_mirror_resume(mirrored);
}

/* ---- events ---- */

static bool activate(int target)
{
    switch (target) {
    case ID_PREVIOUS:
        song_previous();
        break;
    case ID_PAUSE:
        song_pause(song_state() == SONG_PLAYING);
        break;
    case ID_NEXT:
        song_next();
        break;
    default:
        return false;
    }
    return true;
}

bool controls_event(const struct ui_event *event)
{
    if (!ui_overlay_is_shown(&controls))
        return false;
    ui_overlay_keep(&controls);
    if (UI_TOUCH && ui_slider_event(&bar, event)) {
        if (!bar.is_held)
            song_seek(bar.value * 1000);
        return true;
    }
    return event->type == UI_ACTIVATE && activate(event->target);
}
