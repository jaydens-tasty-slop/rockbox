/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "show.h"
#include "controls.h"
#include "pacing.h"
#include "palette.h"
#include "source.h"
#include "views.h"

#define RESTING_RATE    10              /* ticks a second with nothing to do */
#define SETTLING_TIME   (2 * HZ)        /* for the levels to fall at a pause */

const struct view *const views[VIEW_COUNT] = {
    [VIEW_METERS] = &meters_view,
    [VIEW_SCOPE] = &scope_view,
    [VIEW_SPECTRUM] = &spectrum_view,
    [VIEW_SPECTROGRAM] = &spectrogram_view,
    [VIEW_TIDE] = &tide_view,
    [VIEW_BLOOM] = &bloom_view,
};

static bool frozen;
static enum source_state sound;
static int quiet_ticks;                 /* since the sound was paused */
static long last_tick;
static int rate;                        /* ticks a second, as set */

/* ---- the view ---- */

static struct rect view_area(void)
{
    struct rect area = ui_screen_area();

    rect_cut_top(&area, MAX(ui_metrics.margin, ui_corner_rows()));
    if (!UI_TOUCH)
        rect_cut_bottom(&area, ui_metrics.margin);
    return area;
}

void show_changed(struct rect r)
{
    ui_redraw_rect(rect_intersection(r, ui_overlay_free_part(&controls)));
}

static void start_view(void)
{
    palette_load();
    frozen = false;
    bool mirrored = ui_mirror_pause();  /* a view is the same everywhere */
    views[options.view]->enter(view_area());
    ui_mirror_resume(mirrored);
    pacing_restart();
    ui_redraw();
}

static void change_view(int by)
{
    options.view = (options.view + by + VIEW_COUNT) % VIEW_COUNT;
    ui_log("view %s", views[options.view]->name);
    start_view();
}

static void change_style(void)
{
    uint8_t *style = &options.styles[options.view];

    *style = (*style + 1) % views[options.view]->style_count;
    ui_log("style %d", *style);
    start_view();
}

/* ---- time ---- */

static bool screen_is_off(void)
{
    return !rb->is_backlight_on(true);
}

/* Is there anything to update? */
static bool view_moves(void)
{
    if (frozen || sound == SOURCE_NOTHING)
        return false;
    return sound == SOURCE_PLAYING || quiet_ticks < SETTLING_TIME;
}

static void update_sound(int elapsed)
{
    enum source_state before = sound;

    sound = source_update(elapsed);
    quiet_ticks = sound == SOURCE_PLAYING ? 0 : quiet_ticks + elapsed;
    if ((before == SOURCE_NOTHING) != (sound == SOURCE_NOTHING))
        start_view();                   /* the message comes or goes */
}

/* Setting a rate makes a tick due at once, so only a new one is set */
static void set_rate(int per_second)
{
    if (per_second == rate)
        return;
    rate = per_second;
    ui_set_tick_rate(rate);
}

static void choose_rate(bool moving)
{
    if (moving)
        set_rate(pacing_rate());
    else {
        pacing_interrupted();
        set_rate(ui_overlay_is_shown(&controls) ||
                 ui_overlay_is_sliding(&controls) ? HZ / 4 : RESTING_RATE);
    }
}

static void show_tick(void)
{
    long start = *rb->current_tick;
    int elapsed = start - last_tick;
    bool moving;

    last_tick = start;
    ui_overlay_tick(&controls);
    update_sound(elapsed);
    moving = view_moves() && !screen_is_off();
    if (moving) {
        pacing_frame(elapsed);
        bool mirrored = ui_mirror_pause();
        views[options.view]->update(view_area(), elapsed);
        ui_mirror_resume(mirrored);
        ui_draw_now();
    }
    choose_rate(moving);
}

/* ---- drawing ---- */

/* While frozen, also when the controls are away */
static void draw_frozen_mark(void)
{
    struct rect corner = view_area();
    int size = ui_metrics.icon;

    corner = rect_cut_top(&corner, size);
    ui_icon(rect_cut_left(&corner, size), UI_ICON_PAUSE, ui_colors.accent);
}

static void show_draw(void)
{
    if (sound == SOURCE_NOTHING)
        ui_message(rect_inset(view_area(), ui_metrics.gap, 0), UI_ICON_NOTE,
                   ui_tr(VISUALIZER_NOTHING_PLAYS),
                   ui_tr(VISUALIZER_NOTHING_PLAYS_DETAIL));
    else {
        bool mirrored = ui_mirror_pause();
        views[options.view]->draw(view_area());
        ui_mirror_resume(mirrored);
    }
    if (frozen)
        draw_frozen_mark();
    controls_draw(frozen);
}

/* ---- events ---- */

static void open_menu(void)
{
    options_menu();
    show_apply_options();
    ui_replace(&show_screen);
}

static void toggle_frozen(void)
{
    frozen = !frozen;
    ui_log("frozen %d", frozen);
}

static bool key_event(enum ui_event_type key)
{
    controls_show();
    if (key == ui_onward_key()) {
        change_style();
        return true;
    }
    if (key == ui_backward_key()) {
        ui_pop();
        return true;
    }
    switch (key) {
    case UI_KEY_UP:
        change_view(-1);
        break;
    case UI_KEY_DOWN:
        change_view(1);
        break;
    case UI_KEY_SELECT:
        toggle_frozen();
        break;
    case UI_KEY_MENU:
        open_menu();
        break;
    default:
        return false;
    }
    return true;
}

static bool swipe_event(const struct ui_event *event)
{
    int swiped = ui_swipe(event);

    if (swiped)
        change_view(swiped);
    return swiped;
}

static bool button_event(int target)
{
    controls_show();
    if (target == ID_STYLE)
        change_style();
    else if (target == ID_FREEZE)
        toggle_frozen();
    return true;
}

static bool show_event(const struct ui_event *event)
{
    if (event->repeat > 0)
        return true;                    /* a held key does nothing more */
    switch (event->type) {
    case UI_ACTIVATE:
        return button_event(event->target);
    case UI_TOUCH_TAP:
        if (ui_overlay_is_shown(&controls))
            ui_overlay_hide(&controls);
        else
            controls_show();
        return true;
    case UI_TOUCH_UP:
        return swipe_event(event);
    case UI_TOUCH_DOWN:
    case UI_TOUCH_DRAG:
        return false;
    default:
        return key_event(event->type);
    }
}

void show_apply_options(void)
{
    show_screen.keep_awake = options.values[OPTION_AWAKE];
}

/* At the start, and after the menu */
static void show_enter(void)
{
    source_open();
    last_tick = *rb->current_tick;
    rate = show_screen.tick_hz;
    start_view();
    controls_show();
}

struct ui_screen show_screen = {
    .name = "show", .enter = show_enter, .draw = show_draw,
    .event = show_event, .tick = show_tick, .tick_hz = RESTING_RATE,
};
