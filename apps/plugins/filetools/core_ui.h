/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Rockbox's own screens, which cover the app until they are left. */
#ifndef FILETOOLS_CORE_UI_H
#define FILETOOLS_CORE_UI_H

#include "lib/ui/ui.h"
#include "lang.h"
#include "plugintexts/filetools.h"

/* The texts of all the file tools, for each app's struct ui_app: core_ui.c,
 * which every one of them links, has them */
extern const struct ui_text_table filetools_texts;

/* The menu that every screen has. Each app has its own, in the file with its
 * plugin_start(). true: the event was for it. */
bool app_menu_event(const struct ui_event *event);

/* The core starts some of its plugins with the theme's bars on; they would be
 * drawn over the app's screens. Around ui_run(). */
void core_bars_off(void);
void core_bars_back(void);

/* Leave the app for what `status` says, which is what plugin_start() returns
 * then: core_status(ui_run(...)) */
void core_leave_for(enum plugin_status status);
enum plugin_status core_status(enum plugin_status ran);
/* Leave for another plugin, with this file or folder */
void open_in_plugin(const char *plugin, const char *path);

/* The core's list of a song's tags. `tracks` above 1: tag_summary.h made it.
 * `changed` may be NULL. */
void core_show_tags(struct mp3entry *entry, struct tm *changed, int tracks);
/* Rockbox's file browser at `path`, to choose a file; it goes to `chosen`,
 * of MAX_PATH bytes. false: none was chosen */
bool core_browse(const char *path, char *chosen);

#endif
