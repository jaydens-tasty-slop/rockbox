/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Scenes in 16 colours and a pattern of those. The players that show no more
 * at a time always have them so; on the others the user can choose it. */
#ifndef AMBIENT_FEW_COLORS_H
#define AMBIENT_FEW_COLORS_H

#include "lib/ui/ui.h"

#ifdef HAVE_LCD_PALETTE
/* lib/ui does it to all that is drawn */
static inline bool has_few_colors(void) { return true; }
static inline void few_colors_choose(const ui_color *colors, int count)
{
    ui_use_colors(colors, count);
}
static inline void few_colors_show(void) { }
#else
bool has_few_colors(void);
/* A scene starts: its colours, the most important first */
void few_colors_choose(const ui_color *colors, int count);
/* The scene has been drawn */
void few_colors_show(void);
#endif

#endif
