/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The view: the light or scene that is on, and changing it. */
#ifndef AMBIENT_VIEW_H
#define AMBIENT_VIEW_H

#include "state.h"

/* One of them is NULL */
const struct light *view_light(void);
const struct scene *view_scene(void);
/* Of any view */
const char *view_name(int view);
bool view_is_signal(void);

int view_brightness(void);              /* percent, as the user set it */
void view_set_brightness(int percent);

/* Of a light: the place on its strip of colours */
int view_place(void);
void view_set_place(int place);
ui_color view_color(void);

/* The colour's name, or the scene's look */
const char *view_detail(void);
/* What a light or scene has to choose from beside that; NULL: nothing */
const char *view_style(void);
void view_next_style(void);

#endif
