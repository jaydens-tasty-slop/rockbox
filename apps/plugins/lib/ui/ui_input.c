/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A player's keys, its touch panel and game controllers, as ui_events. */
#include "ui_internal.h"
#include "../direction_keys.h"
#include "../touch_edges.h"

/* ---- the players' keys ----
 *
 * Home, as in the core's lists: Back held, a tap of the on/off key, or
 * Up+Left where the keys can be pressed together. The YP4 and M7 have Back,
 * and the TS17's ring reads one key at a time. The YP3-C's M key is both:
 * tapped Back, held Home. */

#if CONFIG_KEYPAD == YP3_PAD
#define SELECT_KEY   BUTTON_SELECT
#ifdef BUTTON_BACK                      /* YP4, M7 */
#define BACK_KEY     BUTTON_BACK        /* held: Home */
#define MENU_KEY     BUTTON_MENU
#define HAVE_A_AND_B                    /* Menu and Back, in games */
#elif !defined(TS17_LARK)
#define HOME_CHORD   (BUTTON_UP | BUTTON_LEFT)
#endif
#elif CONFIG_KEYPAD == TS28_PAD
#define SELECT_KEY   BUTTON_PLAY
#define BACK_KEY     BUTTON_BACK        /* held: Home */
#define MENU_KEY     BUTTON_MENU
#else
#error "plugin UI library: no key map for this keypad"
#endif

#define LONG_PRESS   (7 * HZ / 10)
#define SHEET_PULL   20         /* px down from the top edge: Now Playing */

/* ---- events waiting: a button can make more than one ---- */

static struct ui_event queue[4];
static int queue_length;

/* A system event that ends long work, and is handled after it: its screen
 * would come from the depth of the work, and the app saves then. 0: none.
 * While it waits no button is taken: the core keeps the data of the last
 * one only. */
static long system_event_waiting;
static bool pressed_since;      /* the app last looked for events */

static struct ui_event *emit(int type)
{
    static struct ui_event dropped;

    if (queue_length == (int)ARRAYLEN(queue))
        return &dropped;
    queue[queue_length] = (struct ui_event){ .type = type };
    return &queue[queue_length++];
}

static bool take_event(struct ui_event *event)
{
    if (queue_length == 0)
        return false;
    *event = queue[0];
    queue_length--;
    memmove(queue, queue + 1, queue_length * sizeof(queue[0]));
    return true;
}

/* ---- keys ---- */

static bool is_press(long button)
{
    return !(button & (BUTTON_REL | BUTTON_REPEAT));
}

static void direction_key(long button, enum ui_event_type type)
{
    static int repeat;

    if (button & BUTTON_REL)
        return;
    repeat = button & BUTTON_REPEAT ? repeat + 1 : 0;
    emit(type)->repeat = repeat;
}

/* A key that does one thing when let go and another when held: `long_type`
 * comes once, while it is still down, and then letting go does nothing */
struct long_key { long pressed_at; bool fired; };

static void long_key(struct long_key *key, long button, int type,
                     int long_type)
{
    if (is_press(button)) {
        key->pressed_at = *rb->current_tick;
        key->fired = false;
    } else if (button & BUTTON_REL) {
        if (!key->fired)
            emit(type);
        key->fired = true;
    } else if (!key->fired &&
               TIME_AFTER(*rb->current_tick, key->pressed_at + LONG_PRESS)) {
        key->fired = true;
        emit(long_type);
    }
}

static struct long_key centre;

static void select_key(long button)
{
    if (is_press(button))
        emit(UI_INTERNAL_SELECT_DOWN);
    long_key(&centre, button, UI_KEY_SELECT, UI_KEY_SELECT_LONG);
}

/* ---- keys in games: struct ui_screen's game_keys ---- */

#if defined(HAVE_A_AND_B) || defined(HAVE_PAD_BUTTONS)
/* For a key that means one thing in a game and another elsewhere: held while
 * the screen changes, it does nothing more. `pressed_in` is the key's own:
 * the game's screen that it was pressed on, NULL elsewhere. */
static bool is_held_over(const struct ui_screen **pressed_in, long button)
{
    const struct ui_screen *game = ui_current();

    if (!game->game_keys)
        game = NULL;
    if (is_press(button))
        *pressed_in = game;
    return *pressed_in != game;
}
#endif

#ifdef HAVE_A_AND_B
/* true: it was a game's, or does nothing */
static bool game_key(long button)
{
    static const struct ui_screen *centre_in, *a_in, *b_in;
    long key = button & ~(BUTTON_REL | BUTTON_REPEAT);
    const struct ui_screen **pressed_in = key == SELECT_KEY ? &centre_in :
        key == MENU_KEY ? &a_in : key == BACK_KEY ? &b_in : NULL;

    if (!pressed_in)
        return false;
    if (is_held_over(pressed_in, button))
        return true;
    if (!ui_current()->game_keys)
        return false;
    if (key == SELECT_KEY)
        long_key(&centre, button, UI_KEY_SELECT, UI_KEY_BACK);
    else if (is_press(button))
        emit(key == MENU_KEY ? UI_KEY_A : UI_KEY_B);
    return true;
}
#else
static bool game_key(long button) { (void)button; return false; }
#endif

#ifdef BUTTON_VOL_UP
static void volume_key(long button, int step)
{
    static bool used_by_app;            /* until it is let go */

    if (is_press(button))
        used_by_app = ui_app_uses_volume_key(step);
    if (!used_by_app && !(button & BUTTON_REL))
        rb->adjust_volume(step);
}
#endif

#if defined(BUTTON_POWER) && CONFIG_KEYPAD == YP3_PAD
/* Held, it switches off */
static void on_off_key(long button)
{
    static bool is_tap;

    if (is_press(button))
        is_tap = true;
    else if (button & BUTTON_REPEAT)
        is_tap = false;
    else if (is_tap) {
        is_tap = false;
        emit(UI_INTERNAL_HOME);
    }
}
#endif

/* false: not one of ours */
static bool player_key(long button)
{
    long key = button & ~(BUTTON_REL | BUTTON_REPEAT);

    if (game_key(button))
        return true;
#ifdef BUTTON_VOL_UP
    if (key == BUTTON_VOL_UP || key == BUTTON_VOL_DOWN) {
        volume_key(button, key == BUTTON_VOL_UP ? 1 : -1);
        return true;
    }
#endif
#if defined(BUTTON_POWER) && CONFIG_KEYPAD == YP3_PAD
    if (key == BUTTON_POWER) {
        on_off_key(button);
        return true;
    }
#endif
#if CONFIG_KEYPAD == YP3_PAD && defined(YP3_SL6801)
    /* the YP3-C's M key (button-yp3.c) */
    static struct long_key m;
    if (key == (BUTTON_SELECT | BUTTON_UP) &&
        rb->yp3_board() == YP3_BOARD_YP3C) {
        long_key(&m, button, UI_KEY_BACK, UI_INTERNAL_HOME);
        return true;
    }
#endif
#ifdef BACK_KEY
    static struct long_key back;
    if (key == BACK_KEY) {
#ifdef HAVE_KEYLOCK_SCREEN_OFF
        /* Power: its tap locks (ui_lock.c), and its press comes here only
         * once it is held: Home then, as in the core's screens */
        if (key == KEYLOCK_SCREEN_OFF_BUTTON) {
            if (is_press(button))
                emit(UI_INTERNAL_HOME);
            return true;
        }
#endif
        long_key(&back, button, UI_KEY_BACK, UI_INTERNAL_HOME);
        return true;
    }
#endif
#ifdef MENU_KEY
    if (key == MENU_KEY) {
        if (button & BUTTON_REL)
            emit(UI_KEY_MENU);
        return true;
    }
#endif
    if (key == SELECT_KEY)
        select_key(button);
    else if (key == UP_KEY)
        direction_key(button, UI_KEY_UP);
    else if (key == DOWN_KEY)
        direction_key(button, UI_KEY_DOWN);
    else if (key == LEFT_KEY)
        direction_key(button, UI_KEY_LEFT);
    else if (key == RIGHT_KEY)
        direction_key(button, UI_KEY_RIGHT);
    else
        return false;
    return true;
}

#ifdef HAVE_PAD_BUTTONS
/* A game controller's or keyboard's own buttons; its direction keys are the
 * player's */
static bool controller_button(long button)
{
    static const struct ui_screen *a_in;
    bool in_game = ui_current()->game_keys;

    switch (button & ~(BUTTON_REL | BUTTON_REPEAT)) {
    case BUTTON_PAD_A:
        if (is_held_over(&a_in, button))
            return true;
        if (!in_game)
            select_key(button);
        else if (is_press(button))
            emit(UI_KEY_A);
        return true;
    case BUTTON_PAD_B:
        if (is_press(button))
            emit(in_game ? UI_KEY_B : UI_KEY_BACK);
        return true;
    case BUTTON_PAD_X:
        if (is_press(button))
            emit(UI_KEY_SELECT_LONG);
        return true;
    case BUTTON_PAD_L1:
        direction_key(button, UI_KEY_LEFT);
        return true;
    case BUTTON_PAD_R1:
        direction_key(button, UI_KEY_RIGHT);
        return true;
    case BUTTON_PAD_MENU:
        if (is_press(button))
            emit(UI_KEY_MENU);
        return true;
    case BUTTON_PAD_HOME:
        if (is_press(button))
            emit(UI_INTERNAL_HOME);
        return true;
    default:
        return false;
    }
}
#else
static bool controller_button(long button)
{
    (void)button;
    return false;
}
#endif

static bool lone_key(long button)
{
    return player_key(button) || controller_button(button);
}

#ifdef HOME_CHORD
/* The first key of the chord comes alone: it waits until it can't become the
 * chord any more. On the YP3-S the chord is Up+Right, reported as Up+Left. */
#define CHORD_TICKS (HZ / 20)

static long first_key;                  /* BUTTON_NONE: none waits */
static long first_key_at;

static bool may_begin_chord(long button)
{
    return !ui_current()->diagonals && (button == BUTTON_UP ||
           button == BUTTON_LEFT || button == BUTTON_RIGHT);
}

static void take_first_key(void)
{
    long first = first_key;

    first_key = BUTTON_NONE;
    if (first != BUTTON_NONE)
        lone_key(first);
}

/* The wait for a button is at most `ticks`, or as long as it takes (-1) */
static int until_chord_is_over(int ticks)
{
    int left = MAX(first_key_at + CHORD_TICKS - *rb->current_tick, 0);

    if (first_key == BUTTON_NONE)
        return ticks;
    return ticks < 0 ? left : MIN(ticks, left);
}

/* false: no key waits, or one still does */
static bool chord_is_over(void)
{
    if (first_key == BUTTON_NONE || until_chord_is_over(-1) > 0)
        return false;
    take_first_key();
    return true;
}

/* false: not one of ours */
static bool any_key(long button)
{
    if (button == HOME_CHORD && !ui_current()->diagonals) {
        first_key = BUTTON_NONE;
        emit(UI_INTERNAL_HOME);
        return true;
    }
    take_first_key();
    if (!may_begin_chord(button))
        return lone_key(button);
    first_key = button;
    first_key_at = *rb->current_tick;
    return true;
}
#else
static int until_chord_is_over(int ticks) { return ticks; }
static bool chord_is_over(void) { return false; }
static bool any_key(long button) { return lone_key(button); }
#endif

/* ---- touch ---- */

#ifdef HAVE_TOUCHSCREEN

static struct touch_edges edges;
static enum touchscreen_mode mode_before;
static int start_x, start_y, last_x, last_y;
/* The drag belongs to a screen edge (Home, Back, Now Playing), not to the
 * app */
static bool edge_drag, top_edge_drag;

static struct ui_event *emit_touch(int type, int x, int y)
{
    struct ui_event *event = emit(type);

    event->x = last_x = x;
    event->y = last_y = y;
    event->start_x = start_x;
    event->start_y = start_y;
    return event;
}

/* A finger held still keeps the driver repeating its point. One event for
 * each would keep the plugin drawing and never let the driver see the finger
 * lift. */
static void drag_to(int x, int y)
{
    if (!edge_drag && (x != last_x || y != last_y))
        emit_touch(UI_TOUCH_DRAG, x, y);
}

#ifdef HAVE_TOUCH_GESTURES
static void drag_started(const struct gesture_event *g)
{
    const struct ui_screen *screen = ui_current();
    enum touch_edge edge = touch_edges_drag_start(&edges, g);

    if (edge == TOUCH_EDGE_BACK && screen->owns_drag &&
        screen->owns_drag(g->ox, g->oy)) {
        edges.edge = edge = TOUCH_EDGE_NONE;    /* the drag goes on */
    }
    if (edge != TOUCH_EDGE_NONE)
        edge_drag = true;
    else if (gesture_from_top(g, rb->transition_edge_zone()) &&
             g->y - g->oy > abs(g->x - g->ox)) {
        edge_drag = top_edge_drag = true;
#ifndef HAVE_SHARED_CODEC_PLUGIN_BUFFER
        /* the sheet follows this finger and reads the rest of the touch */
        touch_edges_reset(&edges);
        emit(UI_INTERNAL_NOW_PLAYING);
#endif
    } else
        drag_to(g->x, g->y);
}

/* true: the swipe was an edge's */
static bool edge_released(const struct gesture_event *g)
{
    switch (touch_edges_release(&edges, g)) {
    case TOUCH_EDGE_HOME:
        emit(UI_INTERNAL_HOME);
        return true;
    case TOUCH_EDGE_BACK:
        emit(UI_KEY_BACK);
        return true;
    default:
        break;
    }
    if (top_edge_drag && g->y - g->oy >= SHEET_PULL) {
        emit(UI_INTERNAL_NOW_PLAYING);
        return true;
    }
    return false;
}
#endif

static void finger_lifted(const struct gesture_event *g)
{
    int velocity_x, velocity_y;

    touch_edges_up(&edges);
#ifdef HAVE_TOUCH_GESTURES
    if (edge_released(g))
        return;
#endif
    rb->gesture_vel_get(&edges.v, &velocity_x, &velocity_y);
    struct ui_event *event = emit_touch(UI_TOUCH_UP, g->x, g->y);
    event->from_edge = edge_drag;
    if (!edge_drag) {
        event->velocity_x = velocity_x;
        event->velocity_y = velocity_y;
    }
}

static void touch(long button)
{
    struct gesture_event g;
    bool landed;
    bool gesture = touch_edges_feed(&edges, button, &g, &landed);

    if (landed) {
        edge_drag = top_edge_drag = false;
        start_x = edges.x;
        start_y = edges.y;
        emit_touch(UI_TOUCH_DOWN, start_x, start_y);
    }
    if (!gesture)
        return;
    switch (g.id) {
#ifdef HAVE_TOUCH_GESTURES
    case GESTURE_DRAGSTART:
        drag_started(&g);
        break;
#endif
    case GESTURE_DRAG:
        drag_to(g.x, g.y);
        break;
    case GESTURE_RELEASE:
        finger_lifted(&g);
        break;
    case GESTURE_TAP:
        touch_edges_up(&edges);
        emit_touch(UI_TOUCH_TAP, g.x, g.y);
        break;
    case GESTURE_LONG_PRESS:
        emit_touch(UI_INTERNAL_TOUCH_LONG, g.x, g.y);
        break;
    default:
        break;
    }
}
#endif /* HAVE_TOUCHSCREEN */

/* ---- */

void ui_input_init(void)
{
    queue_length = 0;
    pressed_since = false;
#ifdef HOME_CHORD
    first_key = BUTTON_NONE;
#endif
    rb->button_clear_queue();
#ifdef HAVE_TOUCHSCREEN
    mode_before = rb->touchscreen_get_mode();
    rb->touchscreen_set_mode(TOUCHSCREEN_POINT);
    touch_edges_reset(&edges);
#endif
}

void ui_input_exit(void)
{
#ifdef HAVE_TOUCHSCREEN
    rb->touchscreen_set_mode(mode_before);
#endif
}

/* The core calls it before it gives the card to USB, and before it switches
 * off: at_poweroff() has that one, for it comes from the core's menus too */
static void before_system_event(void *event)
{
    if (*(long *)event == SYS_USB_CONNECTED)
        ui_tell_app_to_leave(PLUGIN_USB_CONNECTED);
}

/* These come in a row, and the core shows nothing for them */
static bool is_volume_event(long event)
{
#ifdef SYS_BT_VOLUME
    if (event == SYS_BT_VOLUME)
        return true;
#endif
#ifdef BUTTON_MULTIMEDIA_VOLUME_UP
    event &= ~BUTTON_REPEAT;
    return event == BUTTON_MULTIMEDIA_VOLUME_UP ||
           event == BUTTON_MULTIMEDIA_VOLUME_DOWN;
#else
    return false;
#endif
}

static long system_event(long event)
{
    if (event == SYS_USB_CONNECTED && ui_app_leaves_before_usb())
        return event;
#ifdef HAVE_USB_AFTER_PLUGIN
    /* While the app holds the heap the core sends it again, and at last asks
     * the user to leave: not if the app is on its way out for this cable */
    static bool passed_on;

    if (event == SYS_USB_CONNECTED) {
        if (ui_is_leaving() && passed_on)
            return event;
        passed_on = true;
    } else if (event == SYS_USB_DISCONNECTED) {
        passed_on = false;
    }
#endif
    long handled = rb->default_event_handler_ex(event, before_system_event,
                                                &event);
    if (handled && !is_volume_event(event))
        ui_redraw();        /* the core may have shown a message */
    return handled;
}

static bool ends_work(long button)
{
    return button == SYS_USB_CONNECTED || button == SYS_POWEROFF ||
           button == SYS_REBOOT;
}

static void handle_waiting_event(void)
{
    long event = system_event_waiting;

    system_event_waiting = 0;
    if (event && system_event(event) == SYS_USB_CONNECTED)
        ui_leave_for_usb();
}

void ui_give_card_to_usb(void)
{
    system_event(SYS_USB_CONNECTED);
    ui_leave_for_usb();
}

void ui_forget_presses(void)
{
    queue_length = 0;
    pressed_since = false;
    handle_waiting_event();
#ifdef HOME_CHORD
    first_key = BUTTON_NONE;
#endif
    while (rb->button_queue_count()) {
        long button = rb->button_get(false);

        if ((button & SYS_EVENT) && system_event(button) == SYS_USB_CONNECTED) {
            ui_leave_for_usb();
            return;             /* the event's data must stay the last */
        }
    }
}

#ifndef HAVE_TOUCHSCREEN
/* The key that ended the core's screen may still be down. The core has to see
 * it let go: otherwise it takes the first press on its next screen for this
 * one, and drops it. Repeats of the key may be waiting before that. */
static void show_core_the_release(void)
{
    while (rb->button_status() != BUTTON_NONE || rb->button_queue_count()) {
        int action = rb->get_action(CONTEXT_STD, HZ / 20);

        if ((action & SYS_EVENT) && system_event(action) == SYS_USB_CONNECTED)
            ui_leave_for_usb();
    }
}
#endif

void ui_input_after_core_screen(void)
{
#ifdef HAVE_TOUCHSCREEN
    touch_edges_reset(&edges);          /* the finger lifted there, unseen */
#else
    show_core_the_release();
#endif
}

/* ---- a message ---- */

/* Is there a new press within `ticks`? Its events stay in the queue, and so
 * does all that came before. */
static bool wait_for_press(int ticks)
{
    long end = *rb->current_tick + ticks;
    bool was_up = false;            /* the press that led here may still last */

    while (TIME_BEFORE(*rb->current_tick, end)) {
        bool is_up = rb->button_status() == BUTTON_NONE;

        if (was_up && !is_up)
            return true;
        was_up |= is_up;
        rb->sleep(1);
    }
    return false;
}

void ui_splash(int ticks, const char *text)
{
    ui_say_now(text);
    rb->splash(ticks > 0, text);    /* a tick: with 0 it may not show yet */
    if (!wait_for_press(ticks - 1))
        return;
    /* all that this press does */
    while (UI_TOUCH && rb->button_status() != BUTTON_NONE)
        rb->sleep(1);
    ui_input_after_core_screen();
    ui_forget_presses();
}

/* ---- during long work ---- */

static bool one_leads_away(bool (*leads_away)(const struct ui_event *event))
{
    for (int i = 0; i < queue_length; i++) {
        int type = queue[i].type;

        if (type == UI_KEY_BACK || type == UI_INTERNAL_HOME ||
            type == UI_INTERNAL_NOW_PLAYING || leads_away(&queue[i]))
            return true;
    }
    return false;
}

/* For the two events that a button can make. None of those that wait leads
 * away: a finger's way goes, where it lifts is what counts, and then the
 * oldest. */
static void make_room(void)
{
    struct ui_event oldest;
    int kept = 0;

    for (int i = 0; i < queue_length; i++)
        if (queue[i].type != UI_TOUCH_DRAG)
            queue[kept++] = queue[i];
    queue_length = kept;
    while (queue_length + 2 > (int)ARRAYLEN(queue))
        take_event(&oldest);
}

static bool is_volume_key(long button)
{
#ifdef BUTTON_VOL_UP
    long key = button & ~(BUTTON_REL | BUTTON_REPEAT);

    return key == BUTTON_VOL_UP || key == BUTTON_VOL_DOWN;
#else
    (void)button;
    return false;
#endif
}

/* The presses stay for the screen; what the system says is done at once,
 * unless it ends the work */
static void take_button(void)
{
    long button = rb->button_get(false);

    make_room();
    if (ends_work(button))
        system_event_waiting = button;
    else if (IS_SYSEVENT(button))
        system_event(button);
    else {
#ifdef HAVE_TOUCHSCREEN
        if (button & BUTTON_TOUCHSCREEN)
            touch(button);
        else
#endif
        if (!any_key(button)) {
            system_event(button);
            return;
        }
        if (is_press(button) && !is_volume_key(button))
            pressed_since = true;
    }
}

bool ui_wants_away(bool (*leads_away)(const struct ui_event *event))
{
    while (!system_event_waiting && !one_leads_away(leads_away)) {
        if (chord_is_over())
            continue;
        if (!rb->button_queue_count())
            return false;
        take_button();
    }
    return true;
}

bool ui_interrupted(void)
{
    while (!system_event_waiting && !pressed_since && rb->button_queue_count())
        take_button();
    return system_event_waiting || pressed_since;
}

bool ui_system_interrupted(void)
{
    while (!system_event_waiting && rb->button_queue_count()) {
        long button = rb->button_get(false);

        if (ends_work(button))
            system_event_waiting = button;
        else if (IS_SYSEVENT(button))
            system_event(button);
    }
    return system_event_waiting;
}

/* ---- */

enum ui_input_result ui_input_get(struct ui_event *event, int timeout)
{
    /* a finger held down sends buttons all the time: they must not put off
     * the caller's deadline */
    long deadline = *rb->current_tick + timeout;

    pressed_since = false;
    while (!take_event(event)) {
        int wait = timeout < 0 ? -1 : MAX(deadline - *rb->current_tick, 0);
        long button;

        wait = until_chord_is_over(wait);
        if (system_event_waiting) {
            button = system_event_waiting;
            system_event_waiting = 0;
        } else if (wait < 0)
            button = rb->button_get(true);
        else
            button = rb->button_get_w_tmo(wait);

        if (button == BUTTON_NONE) {
            if (chord_is_over())
                continue;
            return UI_INPUT_NONE;
        }
#ifdef HAVE_TOUCHSCREEN
        if (button & BUTTON_TOUCHSCREEN)
            touch(button);
        else
#endif
        if (!any_key(button) && system_event(button) == SYS_USB_CONNECTED)
            return UI_INPUT_USB;
        if (queue_length == 0 && ui_damage_pending())  /* such as a message */
            return UI_INPUT_NONE;

        if (timeout >= 0 && queue_length == 0 &&
            !TIME_BEFORE(*rb->current_tick, deadline))
            return UI_INPUT_NONE;
    }
    return UI_INPUT_EVENT;
}
