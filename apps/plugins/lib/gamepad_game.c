/* SPDX-License-Identifier: GPL-2.0-or-later */
#define GAMEPAD_GAME_LIB
#include "gamepad_game.h"

#ifdef HAVE_GAMEPAD_GAMES
#include "pluginlib_actions.h"
#include "touch_edges.h"

static struct plugin_api game_api;
static const struct plugin_api *real;
static struct touch_edges edges;
static enum touch_edge way_out;         /* the last swipe */
static int swiped;                      /* its button, for button_status() */

/* A touch event: the swipe that it ends */
static enum touch_edge finger(long button)
{
    struct gesture_event g;
    enum touch_edge edge = TOUCH_EDGE_NONE;
    bool landed;

    if (!touch_edges_feed(&edges, button, &g, &landed))
        return TOUCH_EDGE_NONE;
    if (g.id == GESTURE_DRAGSTART)
        touch_edges_drag_start(&edges, &g);
    else if (g.id == GESTURE_RELEASE)
        edge = touch_edges_release(&edges, &g);
    if (edge != TOUCH_EDGE_NONE)
        way_out = edge;
    return edge;
}

static bool is_touch(long button)
{
    return !IS_SYSEVENT(button) && (button & BUTTON_TOUCHSCREEN);
}

static long game_button_get_w_tmo(int ticks)
{
    long button;

    /* a game that reads one event a frame isn't given all of a finger's way */
    do {
        button = real->button_get_w_tmo(ticks);
        if (!is_touch(button))
            return button;
        switch (finger(button)) {
        case TOUCH_EDGE_HOME:
            return swiped = BUTTON_PAD_HOME;
        case TOUCH_EDGE_BACK:
            return swiped = BUTTON_PAD_MENU;
        default:
            break;
        }
    } while ((button & BUTTON_REPEAT) && real->button_queue_count() > 0);
    return button;
}

static long game_button_get(bool block)
{
    return game_button_get_w_tmo(block ? TIMEOUT_BLOCK : TIMEOUT_NOBLOCK);
}

/* for a game that only looks at this: a swipe is held for one look */
static int game_button_status(void)
{
    int status = real->button_status() | swiped;

    swiped = BUTTON_NONE;
    return status;
}

static int game_get_custom_action(int context, int timeout,
                                  const struct button_mapping *(*map)(int))
{
    int action = real->get_custom_action(context, timeout, map);
    struct touchevent event;
    long button = BUTTON_TOUCHSCREEN;

    if (action != ACTION_TOUCHSCREEN)
        return action;
    if (real->action_get_touch_event(&event) == TOUCHEVENT_RELEASE)
        button |= BUTTON_REL;
    switch (finger(button)) {
    case TOUCH_EDGE_HOME:
        return PLA_EXIT;
    case TOUCH_EDGE_BACK:
        return PLA_CANCEL;
    default:
        return action;
    }
}

/* The menu reads the touches itself, and has its own ways out */
static int game_do_menu(const struct menu_item_ex *menu, int *start,
                        struct viewport parent[NB_SCREENS], bool hide_theme)
{
    int result = real->do_menu(menu, start, parent, hide_theme);

    touch_edges_reset(&edges);
    way_out = TOUCH_EDGE_NONE;
    swiped = BUTTON_NONE;
    return result;
}

/* false: left without one; *status is the plugin's */
static bool gamepad_comes(enum plugin_status *status)
{
    if (rb->bt_hid_connected())
        return true;
    rb->lcd_clear_display();
    rb->lcd_update();
    rb->splash(0, "This game needs a Bluetooth gamepad. "
                  "Connect one, or swipe up to leave.");
    while (way_out == TOUCH_EDGE_NONE) {
        long button = rb->button_get_w_tmo(HZ / 4);

        if (rb->default_event_handler(button) == SYS_USB_CONNECTED) {
            *status = PLUGIN_USB_CONNECTED;
            return false;
        }
        if (way_out != TOUCH_EDGE_NONE)
            break;
        if (!IS_SYSEVENT(button) && (button & BUTTON_BACK))
            way_out = TOUCH_EDGE_HOME;  /* Power held, as everywhere */
        else if (rb->bt_hid_connected() ||
                 (!IS_SYSEVENT(button) && (button & BUTTON_PAD_ALL))) {
            rb->button_clear_queue();
            rb->lcd_clear_display();
            return true;
        }
    }
    return false;
}

enum plugin_status gamepad_game_run(enum plugin_status (*game)(const void *),
                                    const void *parameter)
{
    const enum touchscreen_mode mode = rb->touchscreen_get_mode();
    enum plugin_status status = PLUGIN_OK;

    real = rb;
    game_api = *real;
    game_api.button_get = game_button_get;
    game_api.button_get_w_tmo = game_button_get_w_tmo;
    game_api.button_status = game_button_status;
    game_api.get_custom_action = game_get_custom_action;
    game_api.do_menu = game_do_menu;
    way_out = TOUCH_EDGE_NONE;
    touch_edges_reset(&edges);
    /* the grid of nine buttons would press directions */
    rb->touchscreen_set_mode(TOUCHSCREEN_POINT);

    rb = &game_api;
    if (gamepad_comes(&status))
        status = game(parameter);
    rb = real;
    rb->touchscreen_set_mode(mode);
    return status == PLUGIN_OK && way_out == TOUCH_EDGE_HOME
           ? PLUGIN_GOTO_ROOT : status;
}

#endif
