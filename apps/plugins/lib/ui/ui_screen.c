/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The stack of screens and the loop that runs them. */
#include "ui_internal.h"
#include "ui_texts_try.h"
#include "../at_poweroff.h"
#include "../helper.h"
#ifdef HAVE_TOUCH_GESTURES
#include "../np_sheet.h"
#endif

#define MAX_SCREENS      8
#define FRAME_TICKS      MAX(HZ / 30, 1)    /* between frames of an animation */
#define MOVED_TICKS      MAX(HZ / 50, 1)    /* and of one that costs little */
#define BOOST_TICK_HZ    15     /* from this rate on the CPU stays boosted */

static const struct ui_app *app;
static int tick_rate, poll_rate;        /* a second; 0: none */
static long next_tick, next_poll;

/* ---- the stack ---- */

static struct { const struct ui_screen *screen; int focus; } stack[MAX_SCREENS];
static int depth;

static bool leaving;
static enum plugin_status leave_status;
static bool app_was_told;               /* its leave() has run */
static bool targets_are_old;            /* of before a key or another screen */

static void leave(enum plugin_status status, const char *why)
{
    if (leaving)
        return;
    ui_log("leave %s", why);
    (void)why;
    leaving = true;
    leave_status = status;
}

/* The question can be answered with Home too: then the app stays. USB during
 * it has made the app leave already. */
static bool app_wants_to_stay(void)
{
    static bool is_asking;
    bool stays;

    if (leaving || !app->may_leave)
        return false;
    if (is_asking)
        return true;
    is_asking = true;
    stays = !app->may_leave();
    is_asking = false;
    if (stays)
        ui_forget_presses();    /* a second Home doesn't ask again */
    return stays;
}

static void ask_and_leave(enum plugin_status status, const char *why)
{
    if (!app_wants_to_stay())
        leave(status, why);
}

void ui_quit(void)
{
    ask_and_leave(PLUGIN_OK, "quit");
}

void ui_leave_for_home(void)
{
    ask_and_leave(PLUGIN_GOTO_ROOT, "home");
}

void ui_quit_to(enum plugin_status status)
{
    leave(status, "from another program");
}

void ui_leave_for_usb(void)
{
    leave(PLUGIN_USB_CONNECTED, "usb");
}

bool ui_is_leaving(void)
{
    return leaving;
}

const struct ui_screen *ui_current(void)
{
    return stack[depth - 1].screen;
}

bool ui_is_open(const struct ui_screen *screen)
{
    for (int i = 0; i < depth; i++)
        if (stack[i].screen == screen)
            return true;
    return false;
}

/* ---- keeping the display on ---- */

static int awake_ticks;                 /* ui_keep_awake(), 0: not in use */
static long last_key;                   /* the tick of it */
static bool awake_is_paused;
static bool light_stays;                /* the backlight's timeout is off */
static volatile bool key_woke_display;

static bool stays_awake(void)
{
    if (ui_is_paused())
        return false;           /* the player may switch itself off */
    if (ui_current()->keep_awake)
        return true;
    return awake_ticks && !awake_is_paused &&
           TIME_BEFORE(*rb->current_tick, last_key + awake_ticks);
}

static void set_light(void)
{
    light_stays = stays_awake();
    if (app->own_backlight)
        return;
    if (light_stays)
        backlight_ignore_timeout();
    else
        backlight_use_settings();
}

/* A key was pressed, or the time is up? */
static void check_light(void)
{
    if (key_woke_display) {
        key_woke_display = false;
        last_key = *rb->current_tick;
    }
    if (stays_awake() != light_stays)
        set_light();
}

void ui_keep_awake(int ticks)
{
    awake_ticks = ticks;
    last_key = *rb->current_tick;
    check_light();
}

void ui_keep_awake_pause(bool paused)
{
    awake_is_paused = paused;
    last_key = *rb->current_tick;       /* one closed it */
    check_light();
}

void ui_key_woke_display(void)
{
    if (!awake_ticks)
        return;
    key_woke_display = true;
    rb->button_queue_post(BUTTON_NONE, 0);      /* ends the loop's wait */
}

/* The top of the stack has changed */
static void show_current(int focus)
{
    const struct ui_screen *screen = ui_current();

    ui_log("screen %s", screen->name);
    targets_are_old = true;
    ui_targets_forget();
    ui_fit_screen(true);
    ui_hint_forget();
    ui_palette_new_screen();
    ui_set_pressed(0);
    ui_set_focus(focus);
    ui_set_tick_rate(screen->tick_hz);
    set_light();
    if (UI_SPEECH)
        ui_speech_screen_changes();
    if (screen->enter)
        screen->enter();
    ui_redraw();
    ui_try_later();
    if (UI_SPEECH)
        ui_speech_screen_opened();
}

void ui_set_tick_rate(int per_second)
{
    if (per_second == tick_rate)
        return;                 /* may be called from the tick itself */
    tick_rate = per_second;
    next_tick = *rb->current_tick;
}

#ifdef HAVE_KEYLOCK_SCREEN_OFF
void ui_ticks_from_now(void)
{
    if (tick_rate)
        next_tick = *rb->current_tick + MAX(HZ / tick_rate, 1);
}
#endif

void ui_set_poll_rate(int per_second)
{
    if (per_second == poll_rate)
        return;                 /* may be called from the poll itself */
    poll_rate = per_second;
    next_poll = *rb->current_tick;
}

#if defined(HAVE_DEVLOG) || defined(SIMULATOR)
void ui_log_limit(const char *limit)
{
    static const char *last;

    if (limit != last)
        ui_log("limit: %s", limit);
    last = limit;
}
#endif

void ui_push(const struct ui_screen *screen)
{
    if (depth == MAX_SCREENS) {
        ui_log_limit("ui_push");
        return;
    }
    if (depth > 0)
        stack[depth - 1].focus = ui_focus();
    stack[depth++].screen = screen;
    show_current(0);
}

void ui_replace(const struct ui_screen *screen)
{
    stack[depth - 1].screen = screen;
    show_current(0);
}

void ui_pop(void)
{
    if (depth == 1) {
        leave(PLUGIN_OK, "back");
        return;
    }
    depth--;
    show_current(stack[depth - 1].focus);
}

static void switching_off(void)
{
    ui_tell_app_to_leave(PLUGIN_POWEROFF);
}

void ui_step_aside(void)
{
    at_poweroff(NULL);
    ui_dark_exit();
    rb->lcd_set_viewport(NULL);
}

/* ---- drawing ---- */

static bool drawing;
static long frame_tick;                 /* the time the frame shows */
#ifdef HAVE_PLUGIN_VSCROLL
static int frame_ticks = FRAME_TICKS;   /* until the next, in an animation */
#else
#define frame_ticks FRAME_TICKS
#endif
static struct rect animated;            /* what to draw for the next one */
static bool blank_first;
static struct rect moved;               /* scrolled, not yet on the LCD */

long ui_now(void)
{
    return drawing ? frame_tick : *rb->current_tick;
}

bool ui_is_animating(void)
{
    return !rect_is_empty(animated);
}

void ui_animate(struct rect r)
{
    animated = rect_is_empty(animated) ? r : rect_union(animated, r);
}

bool ui_app_uses_volume_key(int step)
{
    last_key = *rb->current_tick;
    return app->volume_key && app->volume_key(step);
}

static bool usb_unanswered;

bool ui_app_leaves_before_usb(void)
{
    /* no app: a message of its own before ui_run() */
    if (app && app->leaves_before_usb)
        usb_unanswered = true;
    return usb_unanswered;
}

bool ui_usb_unanswered(void)
{
    return usb_unanswered;
}

void ui_blank_next(void)
{
    blank_first = true;
    ui_input_after_core_screen();
    ui_redraw();
    if (UI_SPEECH)
        ui_speech_repeat();
}

void ui_step_back(void)
{
    at_poweroff(switching_off);
    ui_dark_init();
    ui_lock_init();
    rb->lcd_setfont(FONT_UI);
    if (!app->own_backlight && ui_current()->keep_awake)
        backlight_ignore_timeout();
    ui_blank_next();
}

struct rect ui_screen_area(void)
{
    struct rect area = { 0, 0, LCD_WIDTH, LCD_HEIGHT };

    area = rect_inset(area, ui_metrics.margin, 0);
#ifdef HAVE_TOUCH_GESTURES
    /* the bottom edge is where the Home swipe starts */
    rect_cut_bottom(&area, ui_metrics.margin);
#elif UI_TOUCH
    rect_cut_bottom(&area, ui_metrics.margin / 2);
#endif
#ifdef HAVE_LCD_ROUNDED_CORNERS
    rect_cut_bottom(&area, ui_corner_rows());
#endif
    return area;
}

#ifdef HAVE_LCD_PALETTE
static void draw_background(struct rect strip)
{
    ui_fill(strip, ui_colors.background);
}

static void draw_strip(struct rect strip)
{
    ui_targets_begin();
    draw_background(strip);
    ui_list_watch(true);
    ui_current()->draw();
    ui_toast_draw();
    ui_list_watch(false);
    ui_targets_drawn(strip);
}

static void draw_part(struct rect part)
{
    ui_compose(part, draw_strip);
}

static void blank_screen(void)
{
    blank_first = false;
    ui_compose((struct rect){ 0, 0, LCD_WIDTH, LCD_HEIGHT }, draw_background);
    rb->lcd_update();
}
#else
static void draw_part(struct rect part)
{
    struct rect previous = ui_clip(part);

    ui_targets_begin();
    ui_fill(part, ui_colors.background);
    ui_list_watch(true);
    ui_current()->draw();
    ui_toast_draw();
    ui_list_watch(false);
    ui_targets_drawn(part);
    ui_clip_restore(previous);
}

static void blank_screen(void)
{
    blank_first = false;
    ui_fill((struct rect){ 0, 0, LCD_WIDTH, LCD_HEIGHT },
            ui_colors.background);
    rb->lcd_update();
}
#endif

/* The parts without the rows that aren't ours: up to two for each */
static int without_lent_rows(struct rect *left, const struct rect *parts,
                             int count)
{
    const struct ui_screen *screen = ui_current();
    struct rect lent = { 0, 0, 0, 0 };
    int left_count = 0;

    if (screen->lent_rows)
        lent = screen->lent_rows();
    for (int i = 0; i < count; i++) {
        struct rect above = parts[i], below = parts[i];

        if (rect_is_empty(lent) || !rect_overlaps(parts[i], lent)) {
            left[left_count++] = parts[i];
            continue;
        }
        above.h = lent.y - above.y;
        below.y = rect_bottom(lent);
        below.h = rect_bottom(parts[i]) - below.y;
        if (above.h > 0)
            left[left_count++] = above;
        if (below.h > 0)
            left[left_count++] = below;
    }
    return left_count;
}

static void begin_frame(void)
{
    ui_boost_cpu(true);
    frame_tick = *rb->current_tick;
    animated.w = 0;
    drawing = true;
}

#ifdef HAVE_PLUGIN_VSCROLL
/* A list moves to its place at the frame's time, so that comes first. What
 * else moves is somewhere else by now, or has stopped. */
static void begin_with_moving(void)
{
    struct rect moving = animated;

    begin_frame();
    frame_ticks = FRAME_TICKS;
    if (rect_is_empty(moving))
        return;
    if (ui_list_move(moving))
        frame_ticks = MOVED_TICKS;
    else
        ui_redraw_rect(moving);
}
#endif

static void draw_frame(void)
{
    static const struct rect all = { 0, 0, LCD_WIDTH, LCD_HEIGHT };
    struct rect damage[UI_MAX_DAMAGE], parts[2 * UI_MAX_DAMAGE];
    int count;

#ifdef HAVE_PLUGIN_VSCROLL
    begin_with_moving();
#else
    /* what moves is somewhere else by now, or has stopped */
    if (!rect_is_empty(animated))
        ui_redraw_rect(animated);
#endif
    count = ui_damage_take(damage);
    count = without_lent_rows(parts, damage, count);

    if (blank_first)
        blank_screen();         /* what was there goes at once */

#ifndef HAVE_PLUGIN_VSCROLL
    begin_frame();
#endif
    ui_palette_before_drawing(ui_current()->draw);
    for (int i = 0; i < count; i++)
        draw_part(parts[i]);
    if (ui_palette_update()) {
        count = without_lent_rows(parts, &all, 1);
        for (int i = 0; i < count; i++)
            draw_part(parts[i]);
    }
    ui_check_frame(draw_part);
    drawing = false;
    ui_targets_end();
    ui_boost_cpu(false);

    for (int i = 0; i < count; i++)
        rb->lcd_update_rect(parts[i].x, parts[i].y, parts[i].w, parts[i].h);
    if (!rect_is_empty(moved))
        rb->lcd_update_rect(moved.x, moved.y, moved.w, moved.h);
    moved.w = 0;
}

void ui_draw_unseen(void)
{
    struct rect previous = ui_clip((struct rect){ 0, 0, 0, 0 });

    if (ui_is_dark()) {         /* no frame: what moves goes on here */
        if (!rect_is_empty(animated))
            ui_redraw_rect(animated);
        animated.w = 0;
        frame_tick = *rb->current_tick;
        ui_targets_forget();    /* some may have gone unseen */
    }
    drawing = true;             /* the time stays that of the frame */
    ui_targets_begin();
    ui_current()->draw();
    ui_list_watch(false);
    ui_targets_drawn((struct rect){ 0, 0, 0, 0 });
    drawing = false;
    ui_clip_restore(previous);
}

/* What is to be drawn, or, while the display is off, only the targets that
 * the keys need */
static void draw_if_seen(void)
{
    if (!ui_is_dark()) {
        if (ui_dark_drawing_is_late())
            ui_redraw();
        draw_frame();
        ui_dark_drawn();
    } else {
        ui_dark_draw_later();
        if (targets_are_old) {
            ui_draw_unseen();
            ui_targets_end();
        }
    }
    targets_are_old = false;
}

void ui_draw_now(void)
{
    if (!drawing && ui_damage_pending())
        draw_if_seen();
}

/* A toast stays where it is: its picture that moved along goes */
static void redraw_moved_toast(struct rect r, int dx, int dy)
{
    struct rect toast = ui_toast_area();

    if (!rect_overlaps(toast, r))
        return;
    ui_redraw_rect(toast);
    ui_redraw_rect(rect_intersection(rect_offset(toast, dx, dy), r));
}

void ui_scroll_rect(struct rect r, int dx, int dy)
{
    struct rect kept;

    r = rect_intersection(r, (struct rect){ 0, 0, LCD_WIDTH, LCD_HEIGHT });
    if (rect_is_empty(r) || (dx == 0 && dy == 0))
        return;
    if (UI_SPEECH && ui_speech_reads())
        return;
    if (abs(dx) >= r.w || abs(dy) >= r.h || ui_is_dark()) {
        ui_redraw_rect(r);
        return;
    }
    ui_draw_now();
    ui_move_pixels(r, dx, dy);
    ui_targets_move(r, dx, dy);
    moved = r;
    kept = r;
    /* dx is the panel's: the uncovered side is the same in every language */
    bool was_mirrored = ui_mirror_pause();
    if (dx != 0)
        ui_redraw_rect(dx > 0 ? rect_cut_left(&kept, dx)
                              : rect_cut_right(&kept, -dx));
    if (dy != 0)
        ui_redraw_rect(dy > 0 ? rect_cut_top(&kept, dy)
                              : rect_cut_bottom(&kept, -dy));
    ui_mirror_resume(was_mirrored);
    redraw_moved_toast(r, dx, dy);
}

/* ---- the Now Playing sheet ---- */

static void run_poll(void)
{
    if (app->poll)
        app->poll();
}

#if defined(HAVE_TOUCH_GESTURES) && !defined(HAVE_SHARED_CODEC_PLUGIN_BUFFER)

/* The whole screen with no update of the LCD */
static void draw_under_sheet(void *context)
{
    (void)context;
    draw_part((struct rect){ 0, 0, LCD_WIDTH, LCD_HEIGHT });
}

/* true: the app wants the screen */
static bool sheet_idle(void *context)
{
    const struct ui_screen *before = ui_current();

    (void)context;
    run_poll();
    return leaving || ui_current() != before;
}

static int sheet_wake(void *context)
{
    (void)context;
    return poll_rate ? MAX(HZ / poll_rate, 1) : -1;
}

static void now_playing(void)
{
    struct np_sheet_cfg config = {
        .style = {
            .bg      = ui_native_color(ui_colors.background),
            .surface = ui_native_color(ui_colors.surface),
            .hi      = ui_native_color(ui_colors.surface_high),
            .hair    = ui_native_color(ui_colors.outline),
            .text    = ui_native_color(ui_colors.text),
            .dim     = ui_native_color(ui_colors.text_dim),
            .accent  = ui_native_color(ui_colors.accent),
        },
        .idle = sheet_idle,
        .wake = sheet_wake,
        .draw_under = draw_under_sheet,
#if CONFIG_KEYPAD == TS28_PAD
        .back_button = BUTTON_BACK,
#endif
        .pulling = true,
    };

    if (!app->uses_plugin_buffer)
        config.under_buf = ui_plugin_memory(&config.under_size);

    ui_log("now playing");
    /* the sheet slides over what is in the framebuffer */
    ui_set_pressed(0);
    if (ui_damage_pending())
        draw_frame();
    ui_keep_awake_pause(true);
    int result = np_sheet_run(&config);
    ui_keep_awake_pause(false);
    switch (result) {
    case NP_SHEET_OPEN_WPS:
        ask_and_leave(PLUGIN_GOTO_WPS, "now playing");
        break;
    case NP_SHEET_HOME:
        ui_leave_for_home();
        break;
    case NP_SHEET_USB:
        ui_leave_for_usb();
        break;
    default:
        break;
    }
    ui_log("now playing closed");
    ui_redraw();
}
#else
static void now_playing(void)
{
    ask_and_leave(PLUGIN_GOTO_WPS, "now playing");
}
#endif

/* ---- events ---- */

/* Offer an event to the screen. A used one redraws the screen, unless the
 * handler said what changed. */
static bool offer(const struct ui_event *event)
{
    unsigned times_before = ui_damage_times_said();
    bool used = ui_current()->event && ui_current()->event(event);

    if (used && ui_damage_times_said() == times_before)
        ui_redraw();
    return used;
}

static bool offer_type(enum ui_event_type type)
{
    struct ui_event event = { .type = type };

    return offer(&event);
}

/* `event`: the touch or key that did it */
static bool offer_target(enum ui_event_type type, const struct ui_event *event,
                         int target)
{
    struct ui_event activation = *event;

    activation.type = type;
    activation.target = target;
    return offer(&activation);
}

int ui_loggable(int target)
{
    return ui_current()->is_private ? -1 : target;
}

static void go_back(void)
{
    if (!offer_type(UI_KEY_BACK))
        ui_pop();
}

static void activate(const struct ui_event *event, int target)
{
    ui_log("activate %d", ui_loggable(target));
    if (target == UI_ID_BACK)
        go_back();
    else if (target == UI_ID_MENU)
        offer_type(UI_KEY_MENU);
    else
        offer_target(UI_ACTIVATE, event, target);
}

/* Held Select, or a finger held on a target: the target's own second action
 * or else the screen's menu */
static void activate_long(const struct ui_event *event, int target)
{
    if (target > 0 && offer_target(UI_ACTIVATE_LONG, event, target))
        return;
    offer_type(UI_KEY_MENU);
}

enum ui_event_type ui_onward_key(void)
{
    return ui_mirrored ? UI_KEY_LEFT : UI_KEY_RIGHT;
}

enum ui_event_type ui_backward_key(void)
{
    return ui_mirrored ? UI_KEY_RIGHT : UI_KEY_LEFT;
}

bool ui_is_onward_press(const struct ui_event *event)
{
    return !UI_TOUCH && event->type == ui_onward_key() && event->repeat == 0;
}

static void direction_key(const struct ui_event *event)
{
    static long back_pressed_at;
    static bool went_back;
    const struct ui_screen *screen = ui_current();
    bool vertical = event->type == UI_KEY_UP || event->type == UI_KEY_DOWN;
    bool backward = event->type == ui_backward_key();

    if (!ui_focus_shown()) {
        ui_show_focus(true);            /* the first press only shows it */
        if (!offer(event))
            ui_redraw();
        return;
    }
    if (backward && event->repeat == 0) {
        back_pressed_at = *rb->current_tick;
        went_back = false;
    }

    if (screen->grid && backward && event->repeat > 0) {
        if (!went_back &&
            TIME_AFTER(*rb->current_tick, back_pressed_at + HZ)) {
            went_back = true;
            go_back();
        }
        return;
    }
    if (offer(event))
        return;
    /* around the end only on a fresh press, not while the key repeats */
    bool wrap = (vertical || screen->grid) && event->repeat == 0;
    if (!ui_move_focus(event->type, wrap) && backward && event->repeat == 0)
        go_back();
}

static void touch_event(struct ui_event *event)
{
    static bool stays_put;              /* it hasn't moved or been held */

    ui_show_focus(false);
    switch ((int)event->type) {
    case UI_TOUCH_DOWN:
        stays_put = true;
        event->target = ui_target_at(event->x, event->y);
        ui_set_pressed(event->target);
        offer(event);
        break;
    case UI_TOUCH_DRAG:
        stays_put = false;
        ui_set_pressed(0);
        offer(event);
        break;
    case UI_TOUCH_UP:
        ui_set_pressed(0);
        offer(event);
        break;
    case UI_INTERNAL_TOUCH_LONG:
        if (stays_put && ui_pressed()) {
            int target = ui_pressed();
            ui_set_pressed(0);
            if (target > 0)
                offer_target(UI_ACTIVATE_LONG, event, target);
        }
        break;
    case UI_TOUCH_TAP: {
        int target = ui_pressed();
        ui_set_pressed(0);
        if (target)
            activate(event, target);
        else
            offer(event);
        break;
    }
    }
}

/* A key or a finger ends what is being said */
static bool ends_speech(const struct ui_event *event)
{
    return (int)event->type != UI_TOUCH_DRAG && event->type != UI_TOUCH_UP &&
           event->type != UI_TOUCH_TAP;
}

static void handle(struct ui_event *event)
{
    if (UI_SPEECH && ends_speech(event))
        ui_speech_key();
    switch ((int)event->type) {
    case UI_INTERNAL_HOME:
        ui_leave_for_home();
        break;
    case UI_INTERNAL_NOW_PLAYING:
        if (!app->without_now_playing)
            now_playing();
        break;
    case UI_INTERNAL_SELECT_DOWN:
        if (ui_focus_shown())
            ui_set_pressed(ui_focus());
        break;
    case UI_KEY_SELECT:
        ui_set_pressed(0);
        if (!offer(event) && ui_focus_shown() && ui_focus())
            activate(event, ui_focus());
        break;
    case UI_KEY_SELECT_LONG:
        ui_set_pressed(0);
        if (!offer(event))
            activate_long(event, ui_focus_shown() ? ui_focus() : 0);
        break;
    case UI_KEY_UP:
    case UI_KEY_DOWN:
    case UI_KEY_LEFT:
    case UI_KEY_RIGHT:
        direction_key(event);
        break;
    case UI_KEY_BACK:
        go_back();
        break;
    case UI_KEY_A:
    case UI_KEY_B:
    case UI_KEY_MENU:
        offer(event);
        break;
    default:
        touch_event(event);
        break;
    }
    if (UI_SPEECH)
        ui_speech_look(event->repeat > 0 || event->type == UI_TOUCH_DRAG);
}

void ui_go_where_asked(void)
{
    struct ui_event event;
    enum ui_input_result result;

    while (!leaving && (result = ui_input_get(&event, 0)) != UI_INPUT_NONE) {
        int type = event.type;

        if (result == UI_INPUT_USB)
            ui_leave_for_usb();
        else if (type == UI_INTERNAL_HOME || type == UI_INTERNAL_NOW_PLAYING)
            handle(&event);
    }
}

/* ---- the loop ---- */

/* The sooner of two waits, -1 being for ever */
static int sooner(int wait, int other)
{
    return wait < 0 ? other : other < 0 ? wait : MIN(wait, other);
}

static int ticks_until(long tick)
{
    return MAX(tick - *rb->current_tick, 0);
}

static inline bool is_ticking(void)
{
    return tick_rate && !ui_is_paused();
}

static int time_to_wait(void)
{
    int wait = ui_toast_ticks_left();

    if (ui_damage_pending() && !ui_is_dark())
        return 0;               /* the first focus is set after drawing */
    if (is_ticking())
        wait = sooner(wait, ticks_until(next_tick));
    if (poll_rate)
        wait = sooner(wait, ticks_until(next_poll));
    if (!rect_is_empty(animated) && !ui_is_dark())
        wait = sooner(wait, ticks_until(frame_tick + frame_ticks));
    if (stays_awake())
        wait = sooner(wait, 5 * HZ);
    if (UI_SPEECH)
        wait = sooner(wait, ui_speech_wait());
    wait = sooner(wait, ui_try_wait());
    /* also when the next frame is late: threads of a lower priority than
     * this one run only while it waits */
    if (is_ticking())
        wait = MAX(wait, 1);
    return wait;
}

/* Is it time? Then set the next: from now on if some were missed */
static bool is_due(long *next, int per_second)
{
    long now = *rb->current_tick;

    if (!per_second || TIME_BEFORE(now, *next))
        return false;
    *next += MAX(HZ / per_second, 1);
    if (TIME_BEFORE(*next, now))
        *next = now;
    return true;
}

static void run_what_is_due(void)
{
    const struct ui_screen *screen;

    if (ui_lock_look() && leaving)      /* USB was plugged in */
        return;
    screen = ui_current();
    check_light();
    if (light_stays)
        rb->reset_poweroff_timer();
    if (is_due(&next_poll, poll_rate))
        run_poll();
    if (screen == ui_current() && !ui_is_paused() &&
        is_due(&next_tick, tick_rate))
        screen->tick();
    if (!rect_is_empty(animated) && ticks_until(frame_tick + frame_ticks) == 0)
#ifdef HAVE_PLUGIN_VSCROLL
        draw_if_seen();                 /* what moves alone may cost little */
#else
        ui_redraw_rect(animated);
#endif
}

static void boost_for_screen(void)
{
    static bool boosted;
    bool wanted = !leaving && tick_rate >= BOOST_TICK_HZ && !ui_is_dark();

    if (wanted != boosted) {
        boosted = wanted;
        ui_boost_cpu(wanted);
    }
}

void ui_tell_app_to_leave(enum plugin_status status)
{
    /* no app: a message of its own before ui_run() */
    if (!app || app_was_told)
        return;
    ui_log("told %d", status);
    if (app->leave)
        app->leave(status);
    /* switching off may still fail, and the app goes on */
    app_was_told = status != PLUGIN_POWEROFF;
}

enum plugin_status ui_run(const struct ui_app *the_app)
{
    struct ui_event event;

    app = the_app;
    ui_log("start %s", app->name);
    if (app->texts)
        app->texts->load(app->texts);
    rb->lcd_setfont(FONT_UI);
    ui_theme_load();
    ui_surface_init();
    ui_input_init();
    ui_damage_reset();
    ui_dark_init();
    ui_lock_init();
    at_poweroff(switching_off);     /* once told, an app isn't told again */
    blank_first = true;
    ui_set_poll_rate(app->poll_hz);
    ui_push(app->first);
    if (app->first->grid && !UI_TOUCH)
        ui_toast(ui_tr(UI_HOLD_LEFT));

    while (!leaving) {
        boost_for_screen();
        if (ui_damage_pending())
            draw_if_seen();
        ui_try_languages();
        if (UI_SPEECH)
            ui_speech_run();
        /* events may come faster than they are drawn: no wait below then */
        rb->yield();
        switch (ui_input_get(&event, time_to_wait())) {
        case UI_INPUT_USB:
            ui_leave_for_usb();
            break;
        case UI_INPUT_EVENT:
            last_key = *rb->current_tick;
            targets_are_old = true;
            if (ui_is_dark() && ui_damage_pending())
                draw_if_seen();         /* the key's targets may be new */
            handle(&event);
            targets_are_old = true;
            ui_try_later();
            break;
        case UI_INPUT_NONE:
            break;
        }
        if (!leaving)
            run_what_is_due();
    }

    ui_tell_app_to_leave(leave_status);
    boost_for_screen();
    if (!app->own_backlight)
        backlight_use_settings();
    ui_dark_exit();
    ui_input_exit();
    return leave_status;
}
