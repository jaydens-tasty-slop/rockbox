/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Widgets. Each draws itself in a rectangle in its present state and, where
 * it can be used, registers itself as a target. The plugin holds the state;
 * widgets keep none, except those with a struct. */
#ifndef PLUGIN_UI_WIDGETS_H
#define PLUGIN_UI_WIDGETS_H

#include "ui_anim.h"
#include "ui_draw.h"
#include "ui_screen.h"

/* Targets of the library's own; plugins' ids start at 1 */
enum { UI_ID_BACK = -1, UI_ID_MENU = -2 };

/* The title bar, cut off the top of *area: Back, the title and, with `menu`,
 * the "..." button (UI_KEY_MENU on every player) */
void ui_header(struct rect *area, const char *title, bool menu);
/* The same with one more button beside the menu's; with keys only, give the
 * action a place of its own in the screen (a list row, say) */
void ui_header_action(struct rect *area, const char *title, bool menu,
                      enum ui_icon action, int action_id);

#if UI_TOUCH
/* Only Back, for a screen whose content needs all its height: what it returns,
 * beside Back, is for the app to draw in. The title is only said. */
struct rect ui_header_room(struct rect *area, const char *title);
#endif

/* `text`, or `shorter` where a large font leaves no room for it on a screen
 * for keys: in a line of that width, wrapped in a rectangle, as a key hint.
 * Other players always get `text`. */
const char *ui_line_that_fits(int width, const char *text,
                              const char *shorter);
const char *ui_words_that_fit(struct rect r, const char *text,
                              const char *shorter);
const char *ui_hint_that_fits(const char *text, const char *shorter);

/* What the keys do, cut off the bottom of *area; nothing with touch. Either
 * may be NULL. */
void ui_key_hint(struct rect *area, const char *select, const char *right);
/* The same for a list or another screen where Select does the usual thing: with
 * few lines (ui_has_few_lines()) it leaves the room to them */
void ui_key_hint_if_room(struct rect *area, const char *select);

enum ui_button_style { UI_PRIMARY, UI_SECONDARY, UI_POSITIVE, UI_NEGATIVE };
void ui_button(struct rect r, const char *label, enum ui_button_style style,
               int id);
/* Two buttons side by side. Where a large font needs it, the longer label
 * gets more of the width. */
struct ui_choice { const char *label; enum ui_button_style style; int id; };
void ui_buttons_in(struct rect row, struct ui_choice first,
                   struct ui_choice second);
/* The same, cut off the bottom of *area; if both still don't fit, the first
 * goes above the second */
void ui_button_pair(struct rect *area, struct ui_choice first,
                    struct ui_choice second);
void ui_icon_button(struct rect r, enum ui_icon icon,
                    enum ui_button_style style, int id);
/* A row for buttons, cut off the bottom of *area with the gap over it */
struct rect ui_cut_button_row(struct rect *area);

/* A choice of a few, side by side, one of them selected. Its ids are
 * first_id, first_id + 1... Where a finger is too large for that, only the
 * selected one shows, between two arrows, and it returns true. An arrow's id
 * is that of the option it chooses, so the app's event() is the same. */
bool ui_segments(struct rect r, const char *const *labels, int count,
                 int selected, int first_id);

/* A surface that holds other things; with an id it can be pressed */
void ui_card(struct rect r, int id);
/* A card with a coloured edge, a label and a large value */
void ui_tile(struct rect r, const char *label, const char *value,
             ui_color color, int id);

void ui_toggle(struct rect r, bool on);
void ui_progress(struct rect r, int permille, ui_color color);
/* "3 of 7" as dots */
void ui_page_dots(struct rect r, int current, int count);
/* A large message with an icon in the middle, for empty screens. Where there is
 * no room for it all the icon goes, and then `detail`, whole: `title` has to say
 * enough by itself. */
void ui_message(struct rect r, enum ui_icon icon, const char *title,
                const char *detail);

/* A value set by dragging, or with Left and Right when focused */
struct ui_slider {
    int value, min, max, step;
    int id;
    /* the slider's own */
    struct rect area;
    bool is_held;               /* a finger is on it */
};
void ui_slider(struct rect r, struct ui_slider *slider);
/* true: the slider used the event; read its value again. It also uses the
 * one that a finger lifts with: what has to wait for that looks whether
 * is_held is false. */
bool ui_slider_event(struct ui_slider *slider, const struct ui_event *event);

/* A value under a ruler that a finger drags or flicks past a pointer: for
 * ranges too long for a slider. Every fifth mark is longer, and every tenth
 * has its number if r is high enough. Keys are the app's: ui_ruler_move(). */
struct ui_ruler {
    int value, min, max;        /* min is on a mark */
    int step;                   /* of a drag */
    int mark;                   /* from one mark to the next */
    int pixels;                 /* the same on the screen */
    /* the number at a mark; NULL: the value itself */
    void (*label)(char *text, size_t size, int value);
    /* the ruler's own */
    struct rect grip;
    struct ui_anim position;    /* what is in the middle, 1/16 of a value */
    int drag_from;
};
/* `grip` is where a finger turns it: r, and the number it sets */
void ui_ruler(struct rect r, struct rect grip, struct ui_ruler *ruler);
/* true: the ruler used the event; read its value again */
bool ui_ruler_event(struct ui_ruler *ruler, const struct ui_event *event);
/* A new value from elsewhere, and the ruler runs to it. Setting `value`
 * alone jumps. */
void ui_ruler_move(struct ui_ruler *ruler, int value);

/* A scrolling list of any length. It draws only the rows in view, follows
 * the finger, flings, and keeps the focus in view on players with keys. The
 * rows are the plugin's to draw; the list draws what is behind them. */
struct ui_list {
    int count;
    int row_height;             /* 0: ui_metrics.row */
    void (*draw_row)(struct rect r, int index, bool focused);
    int first_id;               /* row i is target first_id + i; 0: rows are
                                 * only read, and Up and Down scroll */
    int selected;
    /* the list's own */
    struct rect area;
    struct ui_anim scroll;      /* pixels above the area's top */
    int drag_from;
    bool is_tall;               /* a large font: its rows have two lines */
};
void ui_list(struct rect r, struct ui_list *list);
/* true: the list used the event. A tapped row comes as UI_ACTIVATE, but not
 * where the finger only stopped the moving list. */
bool ui_list_event(struct ui_list *list, const struct ui_event *event);
/* Scroll so that the row is in view */
void ui_list_show(struct ui_list *list, int index);
/* These rows have other texts now, and nothing else on the screen has. They
 * are drawn again, alone if the list can move with the panel's own scroll. */
#ifdef HAVE_PLUGIN_VSCROLL
void ui_list_redraw_rows(struct ui_list *list, const int *rows, int count);
#else
#define ui_list_redraw_rows(list, rows, count) ui_redraw()
#endif
/* What is behind a row that is pressed or has the focus, for rows outside a
 * list. ui_list() draws it itself. */
void ui_row_background(struct rect r, int id);
/* The usual row: an icon, a label and a value at the right; either may be
 * UI_ICON_NONE or NULL */
void ui_list_row(struct rect r, enum ui_icon icon, const char *label,
                 const char *value);

/* Two texts on a line, at its left and right. With a large font they share the
 * width, or have two lines if r is high enough. */
void ui_text_pair(struct rect r, const char *left, ui_color left_color,
                  const char *right, ui_color right_color);

/* A wheel of values: dragged, or Up and Down when focused */
struct ui_wheel {
    int value, min, max, step;
    bool wraps;
    int digits;                 /* shown with leading zeros; 0: none */
    const char *const *names;   /* text for min, min + step...; or NULL */
    int id;
    /* the wheel's own */
    struct rect area;
    struct ui_anim offset;      /* from the value to what is in the middle,
                                 * 1/256 of a step; 0 at rest */
    int drag_value;
};
void ui_wheel(struct rect r, struct ui_wheel *wheel);
/* true: the wheel used the event; read its value again */
bool ui_wheel_event(struct ui_wheel *wheel, const struct ui_event *event);

/* Questions and choices in Rockbox's own menus; they return when answered */
bool ui_confirm(const char *question);
/* The same with a name in it: "Delete %s?". A name too long for the question's
 * three lines ends in "...", and the words after it stay. */
bool ui_confirm_name(const char *format, const char *name);
/* Rockbox's keyboard, with `text` in it. false: given up, `text` may have
 * changed */
bool ui_edit_text(char *text, size_t size);

/* Pages of WORDS as display_text() takes them, in the theme's colours. The
 * app leaves if a cable is put in. */
struct style_text;
void ui_show_words(int count, char **words, struct style_text *style);
/* the index chosen, or -1. `selected` is marked; -1: none */
int ui_choose(const char *title, const char *const *options, int count,
              int selected);
/* The app's poll() doesn't run while one of these is open, or the app's menu.
 * An app that may need the screen even then calls this before ui_run():
 * `needs_screen` runs about twice a second instead, and once it says true
 * they close as if by Back, and poll() runs again. It must not touch the
 * screen. Not for Rockbox's keyboard, whose text would be lost. NULL, after
 * ui_run(): no more. */
void ui_close_menus_when(bool (*needs_screen)(void));
/* rb->splash() for a text of the app's own: it is spoken, too, and any key or
 * tap ends it at once and does nothing else. 0 ticks: for work that follows. */
void ui_splash(int ticks, const char *text);
/* A line that shows for a moment without stopping anything. A longer text than
 * this is cut: tools/lang_missing.py --check looks for one in any language. */
#define UI_TOAST_SIZE 64        /* bytes, with the NUL */
void ui_toast(const char *text);
/* The same for five seconds: something went wrong that must be read */
void ui_toast_long(const char *text);

/* The menu every app has: the app's own entries, then Playback, Appearance,
 * Help and About if there is a text for them, and Quit; with voice menus also
 * "Say the screen", once a screen with something to say has been shown. Returns
 * the app's entry chosen, else one of these, both negative. */
enum {
    UI_MENU_LEFT = -1,          /* Back or Quit */
    UI_MENU_SAYS = -2,          /* the screen is said: the app must stay */
};
struct ui_app_menu {
    const char *title;
    const char *const *entries;
    int count;
    /* Each at most 1000 characters and 200 words, about what the text screen
     * has room for; '|' starts a new paragraph */
    const char *help;           /* paragraphs, separated by '|', or NULL */
    const char *help_part;      /* what goes in the place of "{1}" in help: the
                                 * part that not all players have. Or NULL */
    const char *about;          /* the same: credits and licence, or NULL */
    int *selected;              /* where it opens, and what was chosen last:
                                 * keeps its place. NULL: at the top */
    bool no_playback;           /* the app holds the audio buffer or the sound
                                 * output: starting music would take them */
};
int ui_app_menu(const struct ui_app_menu *menu);

#endif
