/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Controls over a picture that has the whole screen: a strip at the top and
 * one at the bottom slide in at a touch, and away after four seconds.
 *
 *     static struct ui_overlay controls = {
 *         .top_height = top_height, .bottom_height = bottom_height,
 *     };
 *
 * The screen's tick() calls ui_overlay_tick(), its draw() draws the picture
 * and then what is in the strips:
 *
 *     struct rect top, bottom;
 *     if (ui_overlay_draw(&controls, &top, &bottom)) {
 *         ui_header(&top, "Lamp", true);
 *         ...
 *     }
 */
#ifndef PLUGIN_UI_OVERLAY_H
#define PLUGIN_UI_OVERLAY_H

#include "ui_anim.h"

struct ui_overlay {
    int (*top_height)(void);
    int (*bottom_height)(void);
    /* its own */
    struct ui_anim slide;
    long used_at;
    bool was_sliding;
};

/* Slide in, and stay for four seconds from now */
void ui_overlay_show(struct ui_overlay *overlay);
void ui_overlay_hide(struct ui_overlay *overlay);
/* Something in it was used, or it has to wait: four seconds from now */
void ui_overlay_keep(struct ui_overlay *overlay);

/* It is there, or on its way in */
bool ui_overlay_is_shown(const struct ui_overlay *overlay);
bool ui_overlay_is_sliding(const struct ui_overlay *overlay);

/* With every tick: slide, and go away in time */
void ui_overlay_tick(struct ui_overlay *overlay);
/* Its contents have changed */
void ui_overlay_redraw(const struct ui_overlay *overlay);
/* While drawing: the strips, empty, and where their contents go. false: it is
 * away. */
bool ui_overlay_draw(const struct ui_overlay *overlay, struct rect *top,
                     struct rect *bottom);
/* The part of the screen that it leaves free: a picture that moves need not
 * be drawn elsewhere */
struct rect ui_overlay_free_part(const struct ui_overlay *overlay);

#endif
