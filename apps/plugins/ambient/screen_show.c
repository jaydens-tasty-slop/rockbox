/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The light or scene over the whole screen, and the controls. */
#include "lamp.h"
#include "brightness.h"
#include "controls.h"
#include "sleep_timer.h"
#include "small_clock.h"
#include "view.h"

#define SLIDE_RATE      25              /* ticks a second */
#define CONTROLS_RATE   4
#define LONGEST_STEP    (HZ / 2)        /* a scene doesn't jump after a wait */
#define PLACE_STEP      10              /* along the colours, with a key */
#define DRAG_START      (LCD_WIDTH / 30)

static bool asleep;                     /* the sleep timer is done */
static long last_tick, shown_since;
static int rate;                        /* ticks a second, as set */
static bool signal_lit;

void scene_changed(struct rect r)
{
    ui_redraw_rect(rect_intersection(r, ui_overlay_free_part(&controls)));
}

/* ---- brightness ---- */

/* As the user set it, less what the sleep timer takes */
static int brightness_now(void)
{
    return view_brightness() * sleep_timer_light() / 100;
}

static void light_up(void)
{
    if (!asleep)
        brightness_set(brightness_now());
}

/* ---- colours ---- */

static ui_color light_now(void)
{
    return ui_mix(0, view_color(), brightness_of_picture(brightness_now()));
}

/* For the players that show few at a time. A scene tells its own when it
 * starts. */
static void tell_colors(void)
{
    /* the light, and places on the bar where its colour is chosen: spread
     * out from the start, for they may not all fit */
    static const unsigned char eighths[] = { 0, 4, 2, 6, 1, 5, 3, 7 };
    ui_color colors[1 + ARRAYLEN(eighths)] = { light_now() };

    if (!view_light())
        return;
    for (unsigned i = 0; i < ARRAYLEN(eighths); i++)
        colors[1 + i] = light_color(view_light(), eighths[i] * STRIP_LENGTH / 8);
    ui_use_colors(colors, ARRAYLEN(colors));
}

/* ---- time ---- */

static int wanted_rate(void)
{
    int wanted = 0;

    if (asleep)
        return 0;
    if (ui_overlay_is_sliding(&controls))
        return SLIDE_RATE;
    if (ui_overlay_is_shown(&controls))
        wanted = CONTROLS_RATE;
    if (view_is_signal())
        wanted = HZ / SIGNAL_STEP;
    return view_scene() ? view_scene()->frames_per_second : wanted;
}

/* Setting a rate makes a tick due at once, so only a new one is set */
static void update_rate(void)
{
    int wanted = wanted_rate();

    if (wanted == rate)
        return;
    rate = wanted;
    ui_set_tick_rate(rate);
}

static void tick_signal(void)
{
    bool lit = signal_is_lit(state.signal_pattern,
                             *rb->current_tick - shown_since);

    if (view_is_signal() && lit != signal_lit)
        scene_changed_all();
    signal_lit = lit;
}

static void tick(void)
{
    int elapsed = MIN(*rb->current_tick - last_tick, LONGEST_STEP);

    last_tick = *rb->current_tick;
    ui_overlay_tick(&controls);
    tick_signal();
    if (view_scene()) {
        loudness_update(elapsed);
        view_scene()->tick(elapsed);
    }
    update_rate();
}

/* ---- the sleep timer ---- */

static void fall_asleep(void)
{
    ui_log("sleep timer over");
    sleep_timer_start(0);
    if (state.sleep_action == SLEEP_PLAYER_OFF) {
        rb->sys_poweroff();
        return;
    }
    if (ui_current() != &show_screen)
        ui_pop();
    asleep = true;
    show_screen.keep_awake = false;     /* the player may go off by itself */
    brightness_off();
    update_rate();
    ui_redraw();
}

/* true: the key or touch was only for that */
static bool wake_up(void)
{
    if (!asleep && !sleep_timer_dims())
        return false;
    if (asleep)
        ui_overlay_show(&controls);
    else {
        sleep_timer_restart();
        ui_toast(ui_tr(AMBIENT_TIMER_RESTARTED));
    }
    asleep = false;
    show_screen.keep_awake = true;
    last_tick = *rb->current_tick;
    light_up();
    update_rate();
    return true;
}

void show_poll(void)
{
    static int picture_before;
    int picture = brightness_of_picture(brightness_now());

    if (sleep_timer_is_over()) {
        fall_asleep();
        return;
    }
    light_up();
    if (ui_current() != &show_screen || asleep)
        return;
    tell_colors();
    small_clock_poll();
    if (view_light() && picture != picture_before)
        scene_changed_all();
    picture_before = picture;
}

/* ---- drawing ---- */

static void draw_light(void)
{
    static const struct rect whole_screen = { 0, 0, LCD_WIDTH, LCD_HEIGHT };
    ui_color color = light_now();

    if (view_is_signal() && !signal_lit)
        color = 0;
    ui_fill(whole_screen, color);
    small_clock_draw(ui_mix(color, 0, 45), color);
}

static void draw(void)
{
    ui_name(UI_ID_SCREEN, view_name(state.view));
    if (asleep) {
        ui_fill((struct rect){ 0, 0, LCD_WIDTH, LCD_HEIGHT }, 0);
        return;
    }
    if (view_scene()) {
        view_scene()->draw();
        few_colors_show();
        small_clock_draw(0xD8D4CC, 0x202020);
    } else
        draw_light();
    controls_draw();
}

/* ---- keys ---- */

static void go_along_colors(int step)
{
    int place = view_place() + step;

    if (view_light()->goes_round)
        place = (place + STRIP_LENGTH) % STRIP_LENGTH;
    view_set_place(place);
}

static void next_style(void)
{
    view_next_style();
    show_view(state.view);
}

static void stir_with_key(void)
{
    view_scene()->touch(random_between(LCD_WIDTH / 5, LCD_WIDTH * 4 / 5),
                        random_between(LCD_HEIGHT / 3, LCD_HEIGHT * 2 / 3));
}

/* The key back (Left, from the right: Right) does its work when pressed, and
 * leaves when held: then what the press changed was not meant */
static struct lamp_state before_back;
static long back_pressed_at;

static void remember_before_back_key(void)
{
    before_back = state;
    back_pressed_at = *rb->current_tick;
}

static void undo_held_back_key(void)
{
    if (back_pressed_at &&
        TIME_BEFORE(*rb->current_tick, back_pressed_at + 2 * HZ))
        state = before_back;
}

/* A light's colours don't change sides with the language. In a scene the key
 * onward stirs it, as the bottom row says. */
static void side_key(enum ui_event_type key)
{
    if (view_light())
        go_along_colors(key == UI_KEY_LEFT ? -PLACE_STEP : PLACE_STEP);
    else if (key == ui_onward_key())
        stir_with_key();
    else
        next_style();
}

static bool key_event(const struct ui_event *event)
{
    if (event->type == UI_KEY_BACK)
        undo_held_back_key();
    back_pressed_at = 0;
    if (event->type == ui_backward_key())
        remember_before_back_key();
    switch (event->type) {
    case UI_KEY_UP:
        view_set_brightness(view_brightness() + BRIGHTNESS_STEP);
        break;
    case UI_KEY_DOWN:
        view_set_brightness(view_brightness() - BRIGHTNESS_STEP);
        break;
    case UI_KEY_LEFT:
    case UI_KEY_RIGHT:
        side_key(event->type);
        break;
    case UI_KEY_SELECT:
        scenes_open();
        return true;
    case UI_KEY_MENU:
        lamp_menu();
        return true;
    default:
        return false;
    }
    ui_overlay_show(&controls);
    ui_redraw();
    return true;
}

/* ---- touch ---- */

/* A finger over a light: up and down, or sideways, whichever it does first */
static bool drag_light(const struct ui_event *event)
{
    enum { UNDECIDED, UP_AND_DOWN, SIDEWAYS };
    static int direction, brightness_before, place_before;
    int across = event->x - event->start_x, up = event->start_y - event->y;

    if (event->type == UI_TOUCH_DOWN) {
        direction = UNDECIDED;
        brightness_before = view_brightness();
        place_before = view_place();
        return false;
    }
    if (direction == UNDECIDED && MAX(abs(across), abs(up)) >= DRAG_START)
        direction = abs(across) > abs(up) ? SIDEWAYS : UP_AND_DOWN;
    if (direction == UP_AND_DOWN)
        view_set_brightness(brightness_before + up * 130 / LCD_HEIGHT);
    else if (direction == SIDEWAYS)
        view_set_place(place_before + across * STRIP_LENGTH / LCD_WIDTH);
    ui_overlay_show(&controls);
    return true;
}

static bool finger_event(const struct ui_event *event)
{
    if (controls_drag(event))
        return true;
    if (event->target || !rect_contains(ui_overlay_free_part(&controls),
                                        event->start_x, event->start_y))
        return false;
    if (view_light())
        return drag_light(event);
    view_scene()->touch(event->x, event->y);
    return false;                       /* it says itself what changes */
}

static bool button_event(int target)
{
    ui_overlay_show(&controls);
    switch (target) {
    case ID_STYLE:
        next_style();
        break;
    case ID_SLEEP:
        choose_sleep_timer();
        break;
    case ID_SCENES:
        scenes_open();
        break;
    default:
        break;
    }
    return true;
}

static bool use_event(const struct ui_event *event)
{
    switch (event->type) {
    case UI_ACTIVATE:
        return button_event(event->target);
    case UI_TOUCH_TAP:
        if (ui_overlay_is_shown(&controls))
            ui_overlay_hide(&controls);
        else
            ui_overlay_show(&controls);
        return true;
    case UI_TOUCH_DOWN:
    case UI_TOUCH_DRAG:
        return finger_event(event);
    case UI_TOUCH_UP:
        return false;
    default:
        return key_event(event);
    }
}

static bool event(const struct ui_event *event)
{
    if (wake_up())
        return true;
    if (!use_event(event))
        return false;
    if (ui_current() == &show_screen) {
        light_up();
        tell_colors();
        update_rate();
    }
    return true;
}

/* ---- */

void show_view(int view)
{
    state.view = view;
    ui_log("view %s, %s", view_name(view), view_detail());
    last_tick = shown_since = *rb->current_tick;
    signal_lit = true;
    tell_colors();
    if (view_scene())
        view_scene()->enter(state.look[view - VIEW_SCENES]);
    ui_redraw();
}

/* At the start, and back from the list. The controls would be in the way of
 * the light, so one line has to do. */
static void enter(void)
{
    static bool hint_given;

    rate = 0;
    light_up();
    show_view(state.view);
    if (UI_TOUCH && !hint_given)
        ui_toast(ui_tr(AMBIENT_TAP_FOR_CONTROLS));
    hint_given = true;
    small_clock_poll();
    update_rate();
}

/* `grid`: Left is a key like the others, and held it leaves */
struct ui_screen show_screen = {
    .name = "show", .enter = enter, .draw = draw, .event = event,
    .tick = tick, .grid = true, .keep_awake = true,
};
