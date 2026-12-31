/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Find Files: its screens. */
#ifndef FILETOOLS_FIND_APP_H
#define FILETOOLS_FIND_APP_H

#include "core_ui.h"
#include "finder.h"
#include "paths.h"
#include "numbers.h"
#include "rows.h"

/* What the next search looks for, and the last one's when the app opens */
extern struct search search;

/* The app's menu with more entries before its own: the one chosen, or -1 */
int find_menu(const char *const *entries, int count);
/* Start the search and show what it finds; or what the last one found */
void find_start(void);
void find_show_last(void);

/* Choose the folder to look in (screen_pick_folder.c) */
extern const struct ui_screen pick_folder_screen;
/* What was found (screen_results.c) */
extern const struct ui_screen results_screen;

#endif
