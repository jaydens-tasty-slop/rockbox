/* SPDX-License-Identifier: GPL-2.0-or-later */
/* How the parts of Lamp call each other. */
#ifndef AMBIENT_LAMP_H
#define AMBIENT_LAMP_H

#include "lib/ui/ui.h"

/* ---- the light or scene over the whole screen (screen_show.c) ---- */

extern struct ui_screen show_screen;
/* Show another light or scene, or the same one anew */
void show_view(int view);
/* A few times a second, whatever is on screen */
void show_poll(void);

/* ---- the others ---- */

void scenes_open(void);                 /* the list, on top */
void lamp_menu(void);
void choose_sleep_timer(void);

#endif
