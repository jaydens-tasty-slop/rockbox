/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the calculator's screens share: the saved state, the three tabs and
 * the screens themselves. */
#ifndef CALC_APP_H
#define CALC_APP_H

#include "lib/ui/ui.h"
#include "lang.h"
#include "plugintexts/calc.h"
#include "bits.h"
#include "calculator.h"
#include "history.h"
#include "resistance.h"

/* On a player with 64 KiB for a plugin the pages below the Tools tab don't
 * fit beside the calculator. SOURCES has the same condition. */
#if PLUGIN_BUFFER_SIZE > 0x10000
#define CALC_ALL_TOOLS
#endif

/* Where a finger covers much of the screen there are two pages of keys instead
 * of the tabs, what is typed shows beside Back, and the menu leads to the
 * tools */
#if UI_TIGHT_TOUCH
#define CALC_PAGES
#endif

enum tab { TAB_BASIC, TAB_SCIENTIFIC, TAB_TOOLS, TAB_COUNT };

/* Targets. Each screen has its own from ID_OWN on. */
enum { ID_TABS = 1, ID_OWN = 10, ID_KEYS = 40, ID_ROWS = 100 };

#define GRAPH_FUNCTIONS 3

struct graph {
    char functions[GRAPH_FUNCTIONS][EDITOR_MAX_TOKENS + 1];
    double center_x, center_y;
    double units_per_pixel_x, units_per_pixel_y;
};

/* All that is kept between runs. A change to it needs a new version. */
#define STATE_VERSION 1

struct state {
    int version;
    int starts;                 /* counted while the first tips are shown */
    int tab;                    /* enum tab */
    int tool;                   /* the row chosen last on the Tools tab */
    struct calculator calculator;
    struct history history;
    struct graph graph;
    double quadratic[3];
    double pair[6];
    char solve_function[EDITOR_MAX_TOKENS + 1];
    double solve_start;
    struct bits bits;
    struct { int kind, from, to; double value; } units;
    struct resistor resistor;
    double resistors[4];        /* ohms; 0: not there */
    double led[3];              /* volts, volts, milliamperes */
};

extern struct state state;

/* ---- tabs.c ---- */

/* Back and the tabs, off the top of *area */
void tabs_draw(struct rect *area);
/* true: it was a tab, or a swipe across to the next */
bool tabs_event(const struct ui_event *event);
/* Is the focus to stay on the tabs? A screen asks when it is entered. */
bool tabs_have_focus(void);
/* Which way the page slides in: -1 from the left, 1 from the right */
int tabs_direction(void);

/* ---- typing a number or a function, screen_calculator.c ---- */

struct entry_request {
    const char *title;          /* label.h's signs are not drawn here */
    bool is_function;           /* of x; else a number */
    /* It was accepted; NULL tokens are never given. A function may have no
     * tokens; the number is given with what was typed for it. */
    void (*done)(const char *tokens, double number);
};

/* Opens a screen with a keypad, and `tokens` to change */
void entry_open(const struct entry_request *entry, const char *tokens);
/* The same with a number, which the first digit typed replaces */
void entry_open_number(const struct entry_request *entry, double number);

/* ---- the screens ---- */

extern const struct ui_screen calculator_screen;
extern const struct ui_screen tools_screen;
extern const struct ui_screen history_screen;
extern const struct ui_screen graph_screen;
extern const struct ui_screen functions_screen;     /* the graph's */
extern const struct ui_screen quadratic_screen;
extern const struct ui_screen pair_screen;
extern const struct ui_screen solve_screen;
extern const struct ui_screen bits_screen;
extern const struct ui_screen units_screen;
extern const struct ui_screen resistor_screen;
extern const struct ui_screen together_screen;      /* series, parallel */
extern const struct ui_screen led_screen;

/* ---- calc.c ---- */

void open_app_menu(void);
#ifdef CALC_PAGES
/* The same from the keys, with what the tabs and the memory's keys do
 * elsewhere, from `first` on. It returns what was chosen, or -1. */
enum { MENU_HISTORY, MENU_TOOLS, MENU_MEMORY, MENU_CLEAR = MENU_MEMORY + 4 };
int open_keys_menu(int first);
#endif

/* On a screen for keys that isn't small: pages that are full with the usual
 * font are closer together, so that nothing at their end is lost */
static inline bool has_large_font(void)
{
    return UI_TIGHT && ui_metrics.text > 22;
}

#endif
