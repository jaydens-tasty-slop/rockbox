/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef WAVEVIEW_APP_H
#define WAVEVIEW_APP_H

#include "lib/ui/ui.h"
#include "lang.h"
#include "plugintexts/waveview.h"

extern const struct ui_screen wave_screen;      /* the first */
extern const struct ui_screen details_screen;

/* The app's menu with the screen's own entries; the one chosen, or -1 */
int app_menu(const char *const *entries, int count);
/* Leave, and the music starts */
void app_leave_to_play(void);

#endif
