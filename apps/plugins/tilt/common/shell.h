/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the tilt apps have in common around their play: the start screen, the
 * wait for a steady hand, fixed time steps, pause, the result and the menu.
 *
 * An app fills in a struct shell_app and hands it to shell_run(). Playing is
 * a loop of steps, TILT_HZ a second whatever the player's speed: step() moves
 * the app's things on by one, then redraw() says which parts of the screen
 * that changed, and draw() draws them. */
#ifndef TILT_SHELL_H
#define TILT_SHELL_H

#include "lib/ui/ui.h"
#include "lib/tilt/tilt.h"
#include "plugintexts/tilt.h"

struct shell_app {
    const char *name;           /* in the dev log, and spoken */
    ui_text_id title;
    ui_text_id how;             /* how to play, a sentence or two */
    ui_text_id help, about;     /* as in struct ui_app_menu */

    /* The start screen: a picture, a line about the best result or NULL, and
     * a second button: its label now, and what it does. `option` may be
     * NULL. */
    void (*picture)(struct rect r);
    const char *(*best)(void);
    const char *(*option)(void);
    void (*change_option)(void);

    /* The start screen's main button; NULL: shell_play() */
    void (*open)(void);

    void (*begin)(void);        /* a new game; what is held now is level */
    void (*step)(void);
    void (*redraw)(void);
    void (*draw)(void);
    /* Events while it plays that don't steer; optional */
    bool (*event)(const struct ui_event *event);
    void (*save)(void);         /* the app is leaving */
    /* Nothing is won or lost: no wait before it starts, and no "Start
     * again" */
    bool is_toy;
};

enum plugin_status shell_run(const struct shell_app *app);

/* Start a new game, in place of the screen that shows */
void shell_play(void);

struct shell_result {
    void (*title)(char *text, size_t size);
    char value[16];             /* large: digits and what ui_digits() has */
    void (*detail)(char *text, size_t size);
    bool is_best;
    ui_text_id next;            /* the main button's label */
    void (*open_next)(void);    /* NULL: shell_play() */
};
/* The game is over: this comes after it */
void shell_finish(const struct shell_result *result);

/* Whole steps since the game began */
unsigned shell_steps(void);

/* The app's menu with the tilt's own entries, on any screen */
void shell_menu(void);

/* `last` is where a thing was drawn: draw it again there and at `now` */
void redraw_moved(struct rect *last, struct rect now);

#endif
