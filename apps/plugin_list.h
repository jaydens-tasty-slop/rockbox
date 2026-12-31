/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/
#ifndef _PLUGIN_LIST_H_
#define _PLUGIN_LIST_H_

#include "tree.h"
#include "icon.h"
#include "screen_access.h"

/* The names and icons in the plugin browser and the Plugins menu. Both are
 * kept in what the directory leaves free of the tree cache's name buffer.
 *
 * Names come from .rockbox/langs/<language>.plugins, then english.plugins;
 * a plugin in neither is listed by its file name. Icons are read from the
 * .rock files as rows come into view (plugin_info.h). */

/* add the plugins that the current directory lists besides its n files: others'
 * that CATEGORIES has there, too. used: how much of the name buffer the names
 * take. Returns how many items there are; the cache is locked. */
int plugin_list_add_shared(struct tree_context *c, int n, int *used);

/* find the names of the n items in the cache, whose file names (or paths)
 * take up the first used bytes of the name buffer; the cache is locked.
 * Folders without plugins (a game's data, its saves) are taken out; returns
 * how many items are left. */
int plugin_list_load(struct tree_context *c, int n, int used);

/* the item's name to show, or NULL */
const char *plugin_list_name(struct tree_context *c, const struct entry *e);
#ifdef HAVE_TOUCHSCREEN
/* made for keys: listed last, dimmed */
bool plugin_list_wants_keys(struct tree_context *c, const struct entry *e);
#endif
/* the current directory's */
const char *plugin_list_dir_name(struct tree_context *c);

/* The names of plugins in a list of its own, looked up at once when it opens.
 * 1 KB: too much for the stack of the menus */
#define PLUGIN_NAMES_MAX    56
struct plugin_names
{
    const char *(*get_path)(int item);  /* viewers/text_viewer */
    int count;
    int missing;
    int used;                           /* of text */
    uint16_t start[PLUGIN_NAMES_MAX];   /* in text; 0: none */
    char text[900];
};
void plugin_names_find(struct plugin_names *names,
                       const char *(*get_path)(int item), int count);
/* NULL: it has none, or there was no room */
const char *plugin_names_get(const struct plugin_names *names, int item);

/* draws the item's icon where the theme has its own in a cell of the
 * iconset's, height tall; false if it has none */
bool plugin_list_draw_icon(struct screen *display, int x, int y, int height,
                           int item);

/* The plugins opened last, newest first */
#define PLUGIN_RECENT_MAX   5
void plugin_recent_add(const char *path);
/* fill the tree cache with them; returns how many */
int plugin_recent_load(struct tree_context *c);

#endif /* _PLUGIN_LIST_H_ */
