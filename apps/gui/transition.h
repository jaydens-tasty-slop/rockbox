/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Animated screen changes, for targets whose LCD driver can show whole
 * frames in step with the panel's refresh (HAVE_UI_TRANSITIONS, lcd.h).
 *
 * A list's OK, cancel or context action prepares one: the screen as shown is
 * kept and the panel holds it while the next screen draws into the
 * framebuffer. When the UI next waits for input the change runs, from the
 * kept screen to the framebuffer, if the screen did change.
 *
 * The touch gestures the changes draw, the edges' swipes, the swipe back and
 * Home (HAVE_TOUCH_GESTURES, which HAVE_UI_TRANSITIONS implies: config.h),
 * work without them too, as with the Screen Transitions setting off: not
 * drawn along, each is decided when the finger lets go.
 */
#ifndef _GUI_TRANSITION_H_
#define _GUI_TRANSITION_H_

#include <stdbool.h>

#ifdef HAVE_UI_TRANSITIONS

enum transition_style {
    TRANSITION_OFF,
    TRANSITION_PUSH,    /* the new screen slides over, the old drifts back */
    TRANSITION_CUBE,    /* the two screens are faces of a turning cube */
    TRANSITION_TILES,   /* tiles flip over in a wave from the touch */
    TRANSITION_STYLES
};

enum transition_kind {
    TRANSITION_FORWARD, /* into something */
    TRANSITION_BACK,    /* out of it */
    TRANSITION_SHEET,   /* a menu that rises over this screen */
    TRANSITION_OVERLAY, /* an alert appears over it or goes: no navigation */
    TRANSITION_DROP,    /* a screen pulled down from the top over this one */
    TRANSITION_HOME,    /* to the main menu: this screen rises away over it */
};

extern int transition_style;        /* the Screen Transitions setting */
#ifdef HAVE_DEVLOG
extern int transition_slowdown;     /* durations times this (the shell's anim) */
#else
#define transition_slowdown 1
#endif
extern const char * const transition_style_names[TRANSITION_STYLES];

/* Before a possible screen change. X, Y: the touch that asked, or -1. A
 * second before the change keeps the first's screen, with its own KIND. */
void transition_set_style(int style);  /* the setting's callback */
void transition_prepare(enum transition_kind kind, int x, int y);
/* An alert over the screen went (the screen as it is shows, a splash or the
 * screen beneath drawn again): if that is the screen beneath, it is off the
 * stack */
void transition_overlay_gone(void);
/* The UI waits for input: a prepared change runs now */
void transition_commit(void);
/* A list's action (after touch decoding) */
void transition_list_action(int action);
/* A WPS action (after touch decoding) */
void transition_wps_action(int action);
/* splash() that waits: before it draws (DRAWN false) and after. A change
 * prepared and not yet shown (the panel held) would drop its only frame: it
 * fades in over the screen as it was instead. (One that doesn't wait, a
 * "Please wait", gives way to the screen it is for and that one's change.) */
void transition_splash(bool drawn);
#endif /* HAVE_UI_TRANSITIONS */

#ifdef HAVE_TOUCH_GESTURES
/* Home (ACTION_STD_MENU) or Now Playing pulled down (ACTION_TREE_WPS) in a
 * screen a menu opened that can only go back (a simple list, a setting's
 * choices, the time, the EQ, a colour, the keyboard), or a caller drops
 * (a menu's GO_TO_ROOT or GO_TO_PREVIOUS_MUSIC): it asks, then goes back
 * as on Back, and each menu, browser or list it goes back through does as
 * from its own (do_menu()). The main menu for Home, the root menu's way to
 * Now Playing for that, or the next input (an ask none took) ends it. Never
 * in a plugin or a screen it opened (its settings list): there it is not
 * asked, nor taken. transition_ask() asks either (ACTION), another action
 * nothing; transition_asked() gives it, or ACTION_NONE.
 * Pulled down (transition_edge_swipe()), not a key's, Now Playing shows
 * over the screen instead, as on a phone (root_menu_now_playing_over()):
 * left as by Back (the swipe back, the bottom's swipe, the music stopping)
 * transition_ask() is true, and the screen draws itself again and goes on
 * as it was. Left for another screen (Home, a browser, a plugin), Home is
 * asked, and the main menu goes on to it (transition_asked_screen()). Not
 * over the radio's, nor one beneath (a screen its context menu opened):
 * the screens go back to that one, as for a key's */
bool transition_ask(int action);
void transition_ask_home(void);
int transition_asked(void);
bool transition_home_asked(void);
int transition_asked_screen(void);
void transition_ask_done(void);
/* do_menu() waits for an action on the main menu's own list (true), or
 * on another, or is done waiting (false): Home has nowhere to go there */
void transition_menu_waits(bool main_menu);
/* Now Playing, pulled down drawn along with the finger, was let go short:
 * it leaves at once, as by Back (true once), the screen beneath shown */
bool transition_pull_refused(void);
/* get_action() begins: the pull an action was is past (a screen that can't
 * have Now Playing over it, the touch in raw mode, drops it too) */
void transition_unpull(void);
#ifdef HAVE_TOUCHSCREEN
/* A list's touch (gui_synclist_do_touchscreen()): a drag from the left edge
 * of a screen entered by a push, below the bars that stay still (a theme's
 * back button), moves that screen with the finger, uncovering the one
 * beneath, and on release springs back (ACTION_NONE) or away
 * (ACTION_STD_CANCEL, already shown). Not drawn (no frames, the setting off,
 * nothing kept beneath) it is ACTION_NONE while it drags, and on release
 * ACTION_STD_CANCEL if it went far enough. Otherwise ACTION_TOUCHSCREEN. */
int transition_swipe_back(void);
/* transition_edge_swipe()'s screens: one that is Now Playing (the WPS, the
 * radio) has no pull; one with no Home (a plugin's keyboard) leaves */
#define EDGE_NO_PULL    0x1
#define EDGE_NO_HOME    0x2
/* A touch (before a theme's touch areas): a drag in from the top or bottom
 * edge is the edge's. Let go far enough in, from the top it gives Now
 * Playing (ACTION_TREE_WPS, while playing; nothing with EDGE_NO_PULL), from
 * the bottom Home (ACTION_STD_MENU; with the frames the whole screen rises
 * with the finger), on every screen but the main menu itself, where it is
 * the list's. With the frames, Now Playing to come over the screen
 * (root_menu_now_playing_nests()) is given as the drag starts, and drops
 * with the finger; let go short, it leaves at once
 * (transition_pull_refused()). With EDGE_NO_HOME the bottom's leaves, undrawn:
 * ACTION_WPS_BROWSE.
 * ACTION_NONE while it drags, ACTION_TOUCHSCREEN for any other touch. */
int transition_edge_swipe(int screen);
/* The top and bottom edges' zones, px from the edge */
int transition_edge_zone(void);
/* The left edge's, where a swipe back starts (transition_swipe_back()) */
int transition_back_zone(void);
struct gesture_event;
/* A swipe let go: taken if it went past a third of a zone and was not on
 * its way back, or was flung (TRAVEL px along the gesture, SPEED px/s) */
bool transition_swipe_taken(int travel, int speed);
/* A drag from the bottom edge that was already moving when it began: Home's,
 * not a list's scroll (g: the drag's first event) */
bool transition_arrived_moving(const struct gesture_event *g);
#endif

#endif /* HAVE_TOUCH_GESTURES */
#endif /* _GUI_TRANSITION_H_ */
