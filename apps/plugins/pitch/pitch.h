/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the screens of Pitch and Speed share */
#ifndef PITCH_PITCH_H
#define PITCH_PITCH_H

#include "player.h"
#include "lang.h"
#include "lib/ui/ui.h"
#include "plugintexts/pitch.h"

extern const struct ui_screen tuning_screen, loop_screen;

extern struct tuning tuning;
/* It was changed: let it be heard. While it goes on changing, only every so
 * often, as each change costs time stretch a seam. */
void tuning_changed(void);
/* What follows from the marks of A-B repeat has changed */
void loop_changed(void);

/* A little faster or slower while something is held: to bring the song in
 * step with another. direction: -1, 1, or 0 to let go */
#define NUDGE_PERCENT 2
void nudge(int direction);
int nudge_direction(void);

/* The app's menu with a screen's own entries */
int pitch_menu(const char *const *entries, int count);

#endif
