/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Which letters the user's font can show. */
#ifndef COVERS_FONT_LETTERS_H
#define COVERS_FONT_LETTERS_H

#include "plugin.h"

/* false: it would be the box that stands for all missing ones */
bool font_has(uint32_t letter);

#endif
