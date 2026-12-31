/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef ACCELEROMETER_SDL_H
#define ACCELEROMETER_SDL_H

#include <stdbool.h>

/* The mouse is at this pixel of the player's screen */
void sim_tilt(int x, int y);
void sim_shake(bool on);
/* Reads fail from now on, or work again */
void sim_accelerometer_toggle(void);

#endif
