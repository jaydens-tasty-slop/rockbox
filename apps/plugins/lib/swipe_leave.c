/* SPDX-License-Identifier: GPL-2.0-or-later */
#define SWIPE_LEAVE_LIB
#include "swipe_leave.h"

#ifdef USE_SWIPE_LEAVE
#include "pluginlib_actions.h"
#include "touch_edges.h"

static struct plugin_api demo_api;
static const struct plugin_api *real;
static struct touch_edges edges;
static enum touch_edge way_out;         /* it is to leave, and by which swipe */
static bool alternate;                  /* two buttons that take turns */

/* The grid's cell of a tap: its button and its action */
static const struct { long button; int action; } cells[3][3] = {
    { { BUTTON_TOPLEFT, ACTION_NONE }, { BUTTON_TOPMIDDLE, PLA_UP },
      { BUTTON_TOPRIGHT, ACTION_NONE } },
    { { BUTTON_MIDLEFT, PLA_LEFT }, { BUTTON_CENTER, PLA_SELECT },
      { BUTTON_MIDRIGHT, PLA_RIGHT } },
    { { BUTTON_BOTTOMLEFT, ACTION_NONE }, { BUTTON_BOTTOMMIDDLE, PLA_DOWN },
      { BUTTON_BOTTOMRIGHT, ACTION_NONE } },
};

/* true: a tap, at edges.x and edges.y */
static bool finger(long button)
{
    struct gesture_event g;
    bool landed;

    if (!touch_edges_feed(&edges, button, &g, &landed))
        return false;
    switch (g.id) {
    case GESTURE_DRAGSTART:
        touch_edges_drag_start(&edges, &g);
        return false;
    case GESTURE_RELEASE:
        touch_edges_up(&edges);
        way_out = touch_edges_release(&edges, &g);
        return false;
    case GESTURE_TAP:
        touch_edges_up(&edges);
        return true;
    default:
        return false;
    }
}

static int tapped_row(void)
{
    return MIN(edges.y * 3 / LCD_HEIGHT, 2);
}

static int tapped_column(void)
{
    return MIN(edges.x * 3 / LCD_WIDTH, 2);
}

/* ---- buttons ---- */

static long touch_to_button(long button)
{
    if (IS_SYSEVENT(button) || !(button & BUTTON_TOUCHSCREEN))
        return button;
    return finger(button) ? cells[tapped_row()][tapped_column()].button
                          : BUTTON_NONE;
}

/* The key for Back, pressed and let go until the demo ends */
static long leaving_button(void)
{
    alternate = !alternate;
    return alternate ? BUTTON_BACK : BUTTON_BACK | BUTTON_REL;
}

/* A finger's way, all of it: some demos look for a button only between their
 * slow pictures */
static bool more_waits(void)
{
    return edges.down && real->button_queue_count() > 0;
}

static long demo_button_get_w_tmo(int ticks)
{
    long button = BUTTON_NONE;

    while (way_out == TOUCH_EDGE_NONE) {
        button = touch_to_button(real->button_get_w_tmo(ticks));
        if (button != BUTTON_NONE || !more_waits())
            break;
    }
    return way_out == TOUCH_EDGE_NONE ? button : leaving_button();
}

static long demo_button_get(bool block)
{
    long button = BUTTON_NONE;

    /* a demo that waits for a button gets one, not a finger's way */
    while (way_out == TOUCH_EDGE_NONE) {
        button = touch_to_button(real->button_get(block));
        if (button != BUTTON_NONE || !(block || more_waits()))
            break;
    }
    return way_out == TOUCH_EDGE_NONE ? button : leaving_button();
}

/* ---- actions ---- */

static int touch_to_action(void)
{
    struct touchevent event;
    long button = BUTTON_TOUCHSCREEN;

    if (real->action_get_touch_event(&event) == TOUCHEVENT_RELEASE)
        button |= BUTTON_REL;
    return finger(button) ? cells[tapped_row()][tapped_column()].action
                          : ACTION_NONE;
}

/* Demos leave by the one or the other; the other may be their menu */
static int leaving_action(void)
{
    alternate = !alternate;
    return alternate ? PLA_EXIT : PLA_CANCEL;
}

static int demo_get_custom_action(int context, int timeout,
                                  const struct button_mapping *(*map)(int))
{
    int action;

    do {
        if (way_out != TOUCH_EDGE_NONE)
            return leaving_action();
        action = real->get_custom_action(context, timeout, map);
        if (action == ACTION_TOUCHSCREEN)
            action = touch_to_action();
    } while (action == ACTION_NONE &&
             (timeout == TIMEOUT_BLOCK || more_waits()));
    return way_out == TOUCH_EDGE_NONE ? action : leaving_action();
}

/* ---- the demo's menu ---- */

/* Home in it leaves the demo too: any menu closes by GO_TO_PREVIOUS */
static int demo_do_menu(const struct menu_item_ex *menu, int *start,
                        struct viewport parent[NB_SCREENS], bool hide_theme)
{
    int result = GO_TO_PREVIOUS;

    if (way_out == TOUCH_EDGE_NONE)
        result = real->do_menu(menu, start, parent, hide_theme);
    touch_edges_reset(&edges);
    if (result == GO_TO_ROOT) {
        way_out = TOUCH_EDGE_HOME;
        result = GO_TO_PREVIOUS;
    }
    return result;
}

/* ---- */

enum plugin_status swipe_leave_run(enum plugin_status (*demo)(const void *),
                                  const void *parameter)
{
    const enum touchscreen_mode mode = rb->touchscreen_get_mode();
    enum plugin_status status;

    real = rb;
    demo_api = *real;
    demo_api.button_get = demo_button_get;
    demo_api.button_get_w_tmo = demo_button_get_w_tmo;
    demo_api.get_custom_action = demo_get_custom_action;
    demo_api.do_menu = demo_do_menu;
    way_out = TOUCH_EDGE_NONE;
    alternate = false;
    touch_edges_reset(&edges);
    rb->touchscreen_set_mode(TOUCHSCREEN_POINT);
    rb->splash(HZ * 3 / 2, "Swipe up to leave");

    rb = &demo_api;
    status = demo(parameter);
    rb = real;
    rb->touchscreen_set_mode(mode);
    return status == PLUGIN_OK && way_out == TOUCH_EDGE_HOME
           ? PLUGIN_GOTO_ROOT : status;
}

#endif
