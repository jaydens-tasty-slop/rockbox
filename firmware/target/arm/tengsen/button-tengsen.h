/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef BUTTON_TENGSEN_H
#define BUTTON_TENGSEN_H

#include <stdint.h>

/* The keys on the PMU's ADC ladder (channel 5): a sample below a step's
 * limit, and above the previous step's, is that step's key. Each player's
 * (tengsen/<player>/button-<player>.c), in rising order; a sample above the
 * last limit is no key. */
struct tengsen_ladder_step
{
    uint16_t below;
    uint16_t button;
};
extern const struct tengsen_ladder_step tengsen_ladder[];
extern const unsigned tengsen_ladder_steps;

/* Connects the key ladder to the ADC, for the player's button_init_device() */
void tengsen_ladder_init(void);

/* The player's keys beyond the ladder and the on/off key (0 if none) */
int tengsen_board_keys(void);

/* All keys, debounced (a change counts once two ticks agree), with a dev
 * build's scripted keys: for the player's button_read_device() */
int tengsen_read_keys(void);

#if defined(HAVE_TOUCHSCREEN) && defined(HAVE_DEVLOG)
/* Dev: the touch part's reports by number of points since the boot;
 * SECONDS > 0 traces them first (button-ts28.c) */
void tengsen_touch_dev(int seconds);
#ifdef TOUCHSCREEN_POINTS
void tengsen_points_dev(int seconds);
#endif
#endif

#endif /* BUTTON_TENGSEN_H */
