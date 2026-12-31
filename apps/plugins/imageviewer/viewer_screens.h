/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef IMAGEVIEWER_SCREENS_H
#define IMAGEVIEWER_SCREENS_H

#include "lib/ui/ui.h"
#include "lang.h"
#include "plugintexts/imageviewer.h"

extern const struct ui_screen picture_screen, settings_screen;

/* The cover of the song that plays; false if it has none. */
bool picture_screen_open_cover(void);
void picture_screen_open(const char *path, bool alone);

#endif
