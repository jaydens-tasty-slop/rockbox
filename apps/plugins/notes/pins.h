/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Which notes stay at the top of the list: the names of their files, a line
 * each in a file of Notes' own. */
#ifndef NOTES_PINS_H
#define NOTES_PINS_H

#include "plugin.h"

/* At the start, before the others */
void pins_recover(void);
/* false: not all of them could be read */
bool pins_for_each(void (*use)(const char *name));
bool pins_has(const char *name);
/* false: it isn't saved, or not yet */
bool pins_set(const char *name, bool is_pinned);

#endif
