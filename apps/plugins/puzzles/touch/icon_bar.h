/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A slim row of buttons with pictures. Sudoku uses this too. */
#ifndef PUZZLE_ICON_BAR_H
#define PUZZLE_ICON_BAR_H

#include "plugin.h"
#include "lib/ui/ui.h"

struct picture {
    enum ui_icon icon;          /* or else */
    const struct ui_stroke *strokes;
    int count;
};

extern const struct picture picture_back, picture_menu, picture_undo,
    picture_redo, picture_erase, picture_pencil, picture_magnify,
    picture_flag, picture_lock, picture_mark, picture_other_way;

struct bar_button {
    int id;
    const struct picture *picture;
    bool on;                    /* a switch, and it is on */
    bool idle;                  /* it would do nothing now */
};

void icon_bar(struct rect r, const struct bar_button *buttons, int count);
/* In words, for speech */
const char *picture_name(const struct picture *picture);

#endif
