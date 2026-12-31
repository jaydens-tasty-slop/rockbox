/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "game_touch.h"

#ifdef USE_GAME_TOUCH
#include "touch_edges.h"

/* A finger may miss the button by a little */
#define BUTTON_TARGET 48
/* Back's swipe starts this near the edge: the rest is for the game's drags */
#define BACK_EDGE 12

struct game_touch game_touch;

static struct touch_edges edges;
static bool on_button, dragged;         /* this finger landed on it, has moved */

void game_touch_begin(void)
{
    rb->touchscreen_set_mode(TOUCHSCREEN_POINT);
    touch_edges_reset(&edges);
    game_touch.held = false;
}

static bool is_on_button(int x, int y)
{
    return x >= LCD_WIDTH - BUTTON_TARGET && y < BUTTON_TARGET;
}

static void drag_started(const struct gesture_event *g)
{
    dragged = true;
#ifdef HAVE_TOUCH_GESTURES
    if (touch_edges_drag_start(&edges, g) == TOUCH_EDGE_BACK
        && g->ox >= BACK_EDGE)
        edges.edge = TOUCH_EDGE_NONE;
    if (edges.edge != TOUCH_EDGE_NONE)
        game_touch.held = false;
#else
    (void)g;
#endif
}

static enum game_touch_event finger_lifted(const struct gesture_event *g)
{
    game_touch.held = false;
#ifdef HAVE_TOUCH_GESTURES
    switch (touch_edges_release(&edges, g)) {
    case TOUCH_EDGE_HOME:
        return GAME_TOUCH_HOME;
    case TOUCH_EDGE_BACK:
        return GAME_TOUCH_MENU;
    default:
        break;
    }
    if (edges.edge != TOUCH_EDGE_NONE)  /* a swipe that was given up */
        return GAME_TOUCH_NONE;
#endif
    if (on_button)
        return is_on_button(g->x, g->y) ? GAME_TOUCH_MENU : GAME_TOUCH_NONE;
    return dragged ? GAME_TOUCH_UP : GAME_TOUCH_TAP;
}

enum game_touch_event game_touch_event(long button)
{
    struct gesture_event g;
    bool landed;
    bool gesture = touch_edges_feed(&edges, button, &g, &landed);

    game_touch.x = edges.x;
    game_touch.y = edges.y;
    if (landed) {
        dragged = false;
        on_button = is_on_button(edges.x, edges.y);
        game_touch.held = !on_button;
    }
    if (!gesture)
        return GAME_TOUCH_NONE;
    switch (g.id) {
    case GESTURE_DRAGSTART:
        drag_started(&g);
        return GAME_TOUCH_NONE;
    case GESTURE_TAP:
    case GESTURE_RELEASE:
        touch_edges_up(&edges);
        return finger_lifted(&g);
    default:
        return GAME_TOUCH_NONE;
    }
}

/* Plain on any game's picture, and in colours that any game has */
void game_touch_draw_button(void)
{
    enum { SIDE = GAME_TOUCH_BUTTON - 8, DOT = 4, BETWEEN = 8 };
    const int x = LCD_WIDTH - SIDE - 4, y = 4;
    const unsigned foreground = rb->lcd_get_foreground();
    const int mode = rb->lcd_get_drawmode();

    rb->lcd_set_drawmode(DRMODE_SOLID);
    rb->lcd_set_foreground(LCD_BLACK);
    rb->lcd_fillrect(x, y, SIDE, SIDE);
    rb->lcd_set_foreground(LCD_WHITE);
    rb->lcd_drawrect(x, y, SIDE, SIDE);
    for (int dot = -1; dot <= 1; dot++)
        rb->lcd_fillrect(x + (SIDE - DOT) / 2 + dot * BETWEEN,
                         y + (SIDE - DOT) / 2, DOT, DOT);
    rb->lcd_set_foreground(foreground);
    rb->lcd_set_drawmode(mode);
}

#endif
