/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A player for the tests of ui_input.c: its keys, its clock and one screen */
#ifndef TEST_INPUT_PLAYER_H
#define TEST_INPUT_PLAYER_H

static long pressed[32];
static int pressed_count;
static volatile long tick;
static long handled;                    /* the last system event */
static bool left_for_usb, drawn_again;
static bool leaves_before_usb;          /* the app */

static int waiting(void) { return pressed_count; }

static long next_button(void)
{
    if (!pressed_count)
        return BUTTON_NONE;
    long button = pressed[0];
    pressed_count--;
    memmove(pressed, pressed + 1, pressed_count * sizeof(pressed[0]));
    return button;
}

static long get(bool block) { (void)block; return next_button(); }
static long get_w_tmo(int ticks) { (void)ticks; return next_button(); }

/* A key that is held from one tick to another */
static struct { long key, from, until; } held;

static int status(void)
{
    return tick >= held.from && tick < held.until ? held.key : BUTTON_NONE;
}

static unsigned pass(unsigned ticks)
{
    for (; ticks; ticks--) {
        long before = status();

        tick++;
        if (status() != before)
            pressed[pressed_count++] = before ? before | BUTTON_REL : status();
    }
    return 0;
}

static void splash(int ticks, const char *text) { (void)text; pass(ticks); }
static void clear(void) { pressed_count = 0; }
static int action(int context, int timeout)
{
    long button = next_button();

    (void)context;
    if (button == BUTTON_NONE)
        pass(timeout);
    return button & SYS_EVENT ? button : 0;
}

static long handle(long event, void (*before)(void *), void *parameter)
{
    (void)before;
    (void)parameter;
    handled = event;
    return event == SYS_BATTERY_UPDATE ? 0 : event;     /* as the core's */
}

const struct input_api input_api = { &tick, waiting, get, get_w_tmo, status,
                                     clear, action, handle, splash, pass };

void ui_tell_app_to_leave(enum plugin_status how) { (void)how; }
void ui_leave_for_usb(void) { left_for_usb = true; }
void ui_redraw(void) { drawn_again = true; }
bool ui_damage_pending(void) { return drawn_again; }
bool ui_app_leaves_before_usb(void) { return leaves_before_usb; }
bool ui_app_uses_volume_key(int step) { (void)step; return false; }

static struct ui_screen screen;
const struct ui_screen *ui_current(void) { return &screen; }

/* The next event's type, -1 if there is none */
static int next_type(void)
{
    struct ui_event event;

    return ui_input_get(&event, 1) == UI_INPUT_EVENT ? (int)event.type : -1;
}

#endif
