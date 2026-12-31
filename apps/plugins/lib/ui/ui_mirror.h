/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Arabic and Hebrew are read from the right, and an app in one of them is laid
 * out from the right too. Then "left" and "right" change places in
 * rect_cut_left(), rect_cut_right(), rect_column(), rect_cell() and in UI_LEFT
 * and UI_RIGHT. So most screens need nothing for it. What is worked out from
 * r.x stays where it is, and so do digits within their number.
 *
 * What is the same in every language, such as a keypad, a board or a graph,
 * is laid out between these two:
 *
 *     bool mirrored = ui_mirror_pause();
 *     keypad_draw(area);
 *     ui_mirror_resume(mirrored);
 */
#ifndef PLUGIN_UI_MIRROR_H
#define PLUGIN_UI_MIRROR_H

#include "plugin.h"

extern bool ui_mirrored;        /* set from the language's texts */

static inline bool ui_mirror_pause(void)
{
    bool was_mirrored = ui_mirrored;

    ui_mirrored = false;
    return was_mirrored;
}

static inline void ui_mirror_resume(bool was_mirrored)
{
    ui_mirrored = was_mirrored;
}

/* A distance in the direction of reading, from left to right, for
 * rect_offset(): pages that slide in from the side they are on. Turns one from
 * a finger back, too. */
static inline int ui_onward(int distance)
{
    return ui_mirrored ? -distance : distance;
}

#endif
