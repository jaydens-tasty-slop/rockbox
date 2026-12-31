/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the screens share: the song that is on, and going to others. */
#ifndef TUNES_APP_H
#define TUNES_APP_H

#include "format.h"

extern const struct ui_screen play_screen, channels_screen, files_screen,
                              pages_screen, settings_screen;

const struct format *app_format(void);

/* Open a song and play it. Says "Opening" meanwhile. If it can't be played,
 * app_problem() is the text that says why. */
void app_open(int file);
/* 1: next, -1: previous (or this one's start, once it has played a while) */
void app_step(int by);
ui_text_id app_problem(void);
bool app_is_opening(void);
/* The song again, after an option that needs it, at the same place */
void app_reopen(void);

/* Another song, or another place in it: the play screen shows that from now
 * on, also what is drawn while the backlight is off */
void play_show_present(void);

void app_apply_repeat(void);
void app_apply_shuffle(void);
void app_menu(void);

#endif
