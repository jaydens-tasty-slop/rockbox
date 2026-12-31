/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The screens of Camera, and what they share. */
#ifndef CAMERA_H
#define CAMERA_H

#include "lib/ui/ui.h"

/* The viewfinder is at the bottom of the stack; the first comes before it if
 * it has something to say, and makes way for it */
extern const struct ui_screen repair_screen;    /* a video that broke off */
extern const struct ui_screen viewfinder_screen;
extern const struct ui_screen gallery_screen;
extern const struct ui_screen settings_screen;

/* The app's part of the menu: help, the credits, and so on. Not while the
 * camera is on. */
void camera_menu(const char *title);
/* Leave the app; plugin_start() returns this status */
void camera_leave_for(enum plugin_status status);

/* For what goes on in the viewfinder whatever is on the screen */
void viewfinder_poll(void);
/* The app leaves, or is about to: complete the video, switch off */
void viewfinder_leave(void);
bool viewfinder_volume_key(int step);
void repair_leave(void);

#endif
