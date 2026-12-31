/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The look: colours by role and sizes by role. Plugins never name a colour
 * value or a pixel size for something that has a role here. */
#ifndef PLUGIN_UI_THEME_H
#define PLUGIN_UI_THEME_H

#include "plugin.h"

typedef unsigned ui_color;              /* 0xRRGGBB */

struct ui_colors {
    ui_color background;
    ui_color surface;                   /* cards, tiles, fields */
    ui_color surface_high;              /* pressed, focused, secondary buttons */
    ui_color outline;                   /* tracks, off states, dividers */
    ui_color text;
    ui_color text_dim;                  /* labels, secondary text */
    ui_color accent;                    /* focus, selection, the main action */
    ui_color positive;                  /* running, start, correct */
    ui_color negative;                  /* stop, delete, wrong, time's up */
    ui_color on_accent;                 /* text on accent, positive, negative */
};

/* Sizes in pixels for this player, grown to fit the user's font */
struct ui_metrics {
    int margin;                         /* screen edge to content */
    int gap;                            /* between neighbouring things */
    int header;
    int button;                         /* a button's height */
    int row;                            /* a list row's height */
    int target;                         /* smallest side of a touch target */
    int hint;                           /* the key hint bar; 0 with touch */
    int icon;
    int radius;                         /* a card's corners */
    int text;                           /* a line of the UI font */
};

extern struct ui_colors ui_colors;
extern struct ui_metrics ui_metrics;

/* Load both: the player's theme's colours, or the light or dark set if the
 * user has fixed one (lib/appearance.h). ui_run() calls it; call it again
 * after the appearance changed. */
void ui_theme_load(void);

/* An app's own colours: a game's pieces, a chart's series. Call it when the
 * screen that uses them comes up, and again after the appearance changed.
 * Players with a palette show only LCD_PALETTE_COLORS colours at a time, and
 * these get what the roles leave, the most important first (at most 20). With
 * 16 only four are sure of a place; the others show as the nearest colour
 * that has one. On other players it does nothing. */
#ifdef HAVE_LCD_PALETTE
void ui_use_colors(const ui_color *colors, int count);
#else
static inline void ui_use_colors(const ui_color *colors, int count)
{
    (void)colors;
    (void)count;
}
#endif

/* `percent` of the way from one colour to the other */
ui_color ui_mix(ui_color from, ui_color to, int percent);

/* true on players worked by touch: use it for wording and size choices, not
 * to give the two kinds of player different features */
#ifdef HAVE_TOUCHSCREEN
#define UI_TOUCH 1
#else
#define UI_TOUCH 0
#endif

/* The player's smaller screens (128x160): show less, not smaller */
#define UI_SMALL (LCD_WIDTH < 176)

/* A large screen that is less high than most: a large font takes so much of
 * it that texts have a shorter form and rows are closer together */
#define UI_TIGHT (!UI_SMALL && LCD_HEIGHT < 320)

/* A tight screen whose buttons are for a finger has the least room for text:
 * ui_text() draws one that is too long narrower before it cuts it */
#define UI_TIGHT_TOUCH (UI_TIGHT && UI_TOUCH)

/* A font larger than those the player's own themes have, on a screen that has
 * few of its lines: for eyes that need it */
static inline bool ui_has_large_font(void)
{
    return !UI_TIGHT && ui_metrics.text > (UI_SMALL ? 15 : 21);
}

/* A small screen with a large font: five lines, and that is all. A screen can
 * leave out the keys' hint and what isn't its main thing. */
static inline bool ui_has_few_lines(void)
{
    return UI_SMALL && ui_has_large_font();
}

/* As on a tight screen for touch, texts have a shorter form, are drawn
 * narrower before they are cut, and rows get a second line */
static inline bool ui_is_short_of_room(void)
{
    return UI_TIGHT_TOUCH || ui_has_large_font();
}

/* With a large font on a tight screen, or a large font: a screen may leave
 * something out */
static inline bool ui_is_crowded(void)
{
    return ui_has_large_font() || (UI_TIGHT_TOUCH && ui_metrics.text > 22);
}

#endif
