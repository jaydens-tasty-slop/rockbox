/* SPDX-License-Identifier: GPL-2.0-or-later */
/* For shortcuts and other plugins:
 *   -p105.9   the pitch in percent
 *   -s90      the speed in percent, if time stretch is on
 *   -k1, -k0  turn time stretch on or off
 *   -q        say nothing
 *   -g        open the screen afterwards
 * A = after the letter is allowed: -s=90 */
#ifndef PITCH_ARGUMENTS_H
#define PITCH_ARGUMENTS_H

#include <stdbool.h>

/* Do what they say; true: open the screen */
bool arguments_run(const char *arguments);

#endif
