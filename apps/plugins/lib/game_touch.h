/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Touch for a game that draws its own screen and reads its own buttons: what a
 * finger does, a menu button that shows how to leave, and the edges' swipes.
 *
 *     game_touch_begin();                      // also after a menu
 *     ...
 *     game_touch_draw_button();                // over each frame, before the
 *                                              // game's lcd_update()
 *     button = rb->button_get(false);
 *     if (button & BUTTON_TOUCHSCREEN)
 *         switch (game_touch_event(button)) {
 *         case GAME_TOUCH_TAP: ... game_touch.x, game_touch.y
 *         case GAME_TOUCH_MENU: ...
 *
 * An app on lib/ui has all this from there. */
#ifndef PLUGIN_LIB_GAME_TOUCH_H
#define PLUGIN_LIB_GAME_TOUCH_H

#include "plugin.h"

#if defined(HAVE_TOUCHSCREEN) && defined(HAVE_MODERN_PLUGINS)
#define USE_GAME_TOUCH

enum game_touch_event {
    GAME_TOUCH_NONE,
    GAME_TOUCH_TAP,             /* it lifted where it had landed */
    GAME_TOUCH_UP,              /* it lifted somewhere else */
    GAME_TOUCH_MENU,            /* the button, or the swipe for Back */
    GAME_TOUCH_HOME,            /* save and return PLUGIN_GOTO_ROOT; a game that
                                 * can't save opens its menu instead */
};

struct game_touch {
    bool held;                  /* a finger is down, and it is the game's */
    int x, y;                   /* where it is, or last was */
};
extern struct game_touch game_touch;

/* The button's square in the top right corner */
#define GAME_TOUCH_BUTTON 36

/* The last words of a help text (display_text.h) in a game that can't save */
#ifdef HAVE_TOUCH_GESTURES
#define GAME_TOUCH_MENU_WORDS \
    "Swipe", "up", "from", "the", "bottom", "or", "tap", "the", "button", \
    "at", "the", "top", "right", "for", "the", "menu."
#else
#define GAME_TOUCH_MENU_WORDS \
    "Tap", "the", "button", "at", "the", "top", "right", "for", "the", "menu."
#endif

/* Whenever the game takes the screen: at its start and after a menu */
void game_touch_begin(void);
/* For each button_get() with BUTTON_TOUCHSCREEN in it */
enum game_touch_event game_touch_event(long button);
void game_touch_draw_button(void);

#endif
#endif
