/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Animation: a value that moves over time. Start it when something changes
 * and read it while drawing. While it runs, the draw function says which part
 * of the screen moves, and that part is drawn again for the next frame:
 *
 *     ui_anim_start(&slide, 240, 0, HZ / 4, UI_EASE_OUT);     (event)
 *
 *     page = rect_offset(page, ui_anim_value(&slide), 0);     (draw)
 *     if (ui_anim_running(&slide))
 *         ui_animate(area);
 *
 * Time comes from the clock, not from frames, so a slow player drops frames
 * and still finishes on time. Animations explain a change; nothing waits for
 * one, and input during one acts at once. */
#ifndef PLUGIN_UI_ANIM_H
#define PLUGIN_UI_ANIM_H

#include "ui_rect.h"

enum ui_easing {
    UI_EASE_LINEAR,
    UI_EASE_OUT,                /* arrives gently: things that move in */
    UI_EASE_IN_OUT,             /* things that move across */
    UI_EASE_BOUNCE,             /* overshoots a little: games, rewards */
};

struct ui_anim {
    int from, to;
    long start_tick;
    int duration;               /* ticks; 0: at its end */
    enum ui_easing easing;
};

void ui_anim_start(struct ui_anim *anim, int from, int to, int duration,
                   enum ui_easing easing);
/* A page of text comes in from `from` pixels beside its place. Where a screen
 * is drawn in strips one frame takes longer than this, as the letters are read
 * from the card again: the page is in its place at once. */
static inline void ui_anim_page_in(struct ui_anim *anim, int from)
{
#ifdef HAVE_LCD_PALETTE
    ui_anim_start(anim, from, 0, 0, UI_EASE_OUT);
#else
    ui_anim_start(anim, from, 0, HZ / 5, UI_EASE_OUT);
#endif
}

/* From where it is now to a new end */
void ui_anim_retarget(struct ui_anim *anim, int to, int duration);
int ui_anim_value(const struct ui_anim *anim);
bool ui_anim_running(const struct ui_anim *anim);

/* While drawing: r is moving, draw it again for the next frame */
void ui_animate(struct rect r);
/* The time to draw for, in ticks: the same for everything in one frame */
long ui_now(void);

#endif
