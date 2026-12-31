/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Only in the simulator: ui_texts_try.c */
#ifndef PLUGIN_UI_TEXTS_TRY_H
#define PLUGIN_UI_TEXTS_TRY_H

#include "ui_texts_file.h"

#ifdef SIMULATOR
/* After an event: once no other has come for a while, draw the screen in the
 * other languages too */
void ui_try_later(void);
int ui_try_wait(void);                  /* ticks until then, or -1 */
void ui_try_languages(void);
/* The language being tried, or NULL */
const char *ui_trying(void);
/* Rockbox's text in that language, or NULL */
const char *ui_try_rockbox_text(int id);

/* In ui_texts.c: the texts of an open file in place of the player's language */
void ui_texts_borrow(int file, struct ui_texts_memory room);
void ui_texts_give_back(void);
#else
#define ui_try_later() do { } while (0)
#define ui_try_wait() (-1)
#define ui_try_languages() do { } while (0)
#define ui_try_rockbox_text(id) NULL
#endif

#endif
