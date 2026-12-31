/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What slides in over the lyrics when the player is touched: the song, where
 * it is, and the buttons. As in Visualizer. */
#ifndef LYRICS_CONTROLS_H
#define LYRICS_CONTROLS_H

#include "lib/ui/ui.h"

extern struct ui_overlay controls;

void controls_show(void);
/* The same for a new song: its name matters more than a hint */
void controls_show_song(void);
void controls_hide(void);
/* With keys: up or down by a step, and say how loud it is now */
void controls_change_volume(int step);

/* With every tick: slide, follow the song, and go away after a while */
void controls_tick(void);
void controls_draw(void);
/* The part of the screen that they leave free */
struct rect controls_free_area(void);
/* true: it was for one of the buttons or the song's bar */
bool controls_event(const struct ui_event *event);

#endif
