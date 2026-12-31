/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The screens of Dice. Each of these puts one on top. */
#ifndef DICE_H
#define DICE_H

#include "lib/ui/ui.h"
#include "plugintexts/tabletop.h"

/* The tray: always at the bottom of the stack */
extern const struct ui_screen dice_roll_screen;

void set_edit_open(void);
void saved_open(void);
void history_open(void);
void coin_open(void);
void number_open(void);

/* A menu with `entries` first; returns the one chosen, or -1 */
int dice_menu(const char *title, const char *const *entries, int count);

/* Back to the tray, and roll */
void roll_from_above(void);

/* "2 to 12": what a roll can give */
void write_range(char *text, size_t size, int lowest, int highest);

/* "4 + 6 + 3": what the dice show, and the modifier */
struct roll;
void write_roll_parts(char *text, size_t size, const struct roll *roll);

/* A shake of the player since the last call. A screen that rolls on it asks
 * dice_shake_rate() times a second, 0 being never: there is no sensor, or the
 * user doesn't want it. The rate changes, so its tick sets it again. */
bool dice_was_shaken(void);
int dice_shake_rate(void);

#endif
