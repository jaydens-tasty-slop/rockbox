/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Fire by itself, in the games that are steered and fired at once: a panel
 * that reports one finger can't do both on the on-screen pad. One setting for
 * all of them, on where the panel is such a one. */
#ifndef PLUGIN_AUTOFIRE_H
#define PLUGIN_AUTOFIRE_H

#include "plugin.h"

bool autofire_get(void);        /* reads a file: once at a game's start */

void autofire_set(bool is_on);
/* The entry for a game's menu, which says whether it is on */
const char *autofire_name(bool is_on);

#endif
