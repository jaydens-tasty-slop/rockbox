/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PLAYER_NAME_H
#define PLAYER_NAME_H

#include <stddef.h>

/* What the player is called: "YP3-S", "TS28". MODEL_NAME, the build's, goes
 * on with the chip and is the same on all players that share a build.
 * Returns text. */
char *player_name(char *text, size_t size);

#endif
