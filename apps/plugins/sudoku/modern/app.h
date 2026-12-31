/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the screen and the menu share. */
#ifndef SUDOKU_APP_H
#define SUDOKU_APP_H

#include "lib/ui/ui.h"

struct settings {                       /* 0 or 1 each */
    int coloured_numbers;
    int show_marks;
    int tidy_marks;                     /* a number erases its marks around */
};
extern struct settings settings;

extern const struct ui_screen board_screen;

void app_menu(void);                    /* main.c */

/* Another board: start at its top left, with the pencil put away */
void board_screen_reset(void);
/* Say "Solved!" if it is, once */
void board_screen_check(void);

#endif
