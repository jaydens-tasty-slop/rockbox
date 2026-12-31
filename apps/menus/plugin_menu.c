/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2010 Thomas Martitz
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

#include <stdbool.h>
#include <string.h>
#include "config.h"
#include "lang.h"
#include "menu.h"
#include "action.h"
#include "settings.h"
#include "rbpaths.h"
#include "root_menu.h"
#include "tree.h"
#ifdef HAVE_PLUGIN_INFO
#include "filetypes.h"
#include "misc.h"
#include "plugin.h"
#include "plugin_list.h"
#include "string-extra.h"
#include "talk.h"
#endif

enum {
    GAMES,
    APPS,
    DEMOS,
#ifdef HAVE_MODERN_PLUGINS
    BLUETOOTH,
#endif
};

static const struct {
    const char *path;
    int id;
} items[] = {
    { PLUGIN_GAMES_DIR, LANG_PLUGIN_GAMES },
    { PLUGIN_APPS_DIR,  LANG_PLUGIN_APPS  },
    { PLUGIN_DEMOS_DIR, LANG_PLUGIN_DEMOS },
#ifdef HAVE_MODERN_PLUGINS
    { PLUGIN_BLUETOOTH_DIR, LANG_BLUETOOTH },
#endif
};

/* if handler is active we are waiting to reenter menu */
static void pm_handler(unsigned short id, void *data)
{
    remove_event(id, data);
}

static int plugins_menu(void* param)
{
    intptr_t item = (intptr_t)param;
    int ret;

    static struct browse_context browse = {
        .dirfilter = SHOW_PLUGINS,
        .icon = Icon_Plugin,
    };
    browse.root = items[item].path;
    browse.title = str(items[item].id);

    ret = rockbox_browse(&browse);

    if (ret == GO_TO_PREVIOUS)
        return 0;
    if (ret == GO_TO_PLUGIN)
        add_event(SYS_EVENT_USB_INSERTED, pm_handler);

    return ret;
}

static int selected; /* kept for when the menu is back */

static int menu_callback(int action,
                         const struct menu_item_ex *this_item,
                         struct gui_synclist *this_list)
{
    (void)this_item;

    if (action == ACTION_ENTER_MENUITEM)
    {
        this_list->selected_item = selected;
        if (!add_event(SYS_EVENT_USB_INSERTED, pm_handler))
        {
            action = ACTION_STD_OK; /* event exists -- reenter menu */
        }
        remove_event(SYS_EVENT_USB_INSERTED, pm_handler);
    }
    else if (action == ACTION_STD_OK)
    {
        selected = gui_synclist_get_sel_pos(this_list);
    }
    return action;
}

#define ITEM_FLAG (MENU_FUNC_CHECK_RETVAL)

MENUITEM_FUNCTION_W_PARAM(games_item, ITEM_FLAG, ID2P(LANG_PLUGIN_GAMES),
                          plugins_menu, (void*)GAMES, NULL, Icon_Folder);
MENUITEM_FUNCTION_W_PARAM(apps_item,  ITEM_FLAG, ID2P(LANG_PLUGIN_APPS),
                          plugins_menu, (void*)APPS,  NULL, Icon_Folder);
MENUITEM_FUNCTION_W_PARAM(demos_item, ITEM_FLAG, ID2P(LANG_PLUGIN_DEMOS),
                          plugins_menu, (void*)DEMOS, NULL, Icon_Folder);
#ifdef HAVE_MODERN_PLUGINS
MENUITEM_FUNCTION_W_PARAM(bluetooth_item, ITEM_FLAG, ID2P(LANG_BLUETOOTH),
                          plugins_menu, (void*)BLUETOOTH, NULL, Icon_Folder);
#define BLUETOOTH_ITEM , &bluetooth_item
#else
#define BLUETOOTH_ITEM
#endif

#ifdef HAVE_PLUGIN_INFO
/* The plugins opened last, below the folders */
static int recent_count;

static int recent_open(void *param)
{
    struct tree_context *c = tree_get_context();
    char path[MAX_PATH];    /* the tree cache can move */

    strmemccpy(path, tree_get_entry_at(c, (intptr_t)param)->name,
               sizeof(path));
    plugin_open(path, NULL);
    selected = ARRAYLEN(items); /* it's the newest when the menu is back */
    return GO_TO_PLUGIN;
}

static char *recent_name(int selected_item, void *data,
                         char *buffer, size_t buffer_len)
{
    (void)selected_item;
    struct tree_context *c = tree_get_context();
    const struct entry *e = tree_get_entry_at(c, (intptr_t)data);
    const char *name = plugin_list_name(c, e);

    if (name)
    {
        strmemccpy(buffer, name, buffer_len);
        return buffer;
    }
    return strip_extension(buffer, buffer_len, strrchr(e->name, '/') + 1);
}

static int recent_speak(int selected_item, void *data)
{
    char buffer[MAX_FILENAME];

    talk_spell(recent_name(selected_item, data, buffer, sizeof(buffer)),
               false);
    return 0;
}

static int recent_callback(int action, const struct menu_item_ex *this_item,
                           struct gui_synclist *this_list)
{
    (void)this_list;
    if (action != ACTION_REQUEST_MENUITEM)
        return action;
    intptr_t item = (intptr_t)this_item->function_param->param;
    if (item == 0)
        recent_count = plugin_recent_load(tree_get_context());
    return item < recent_count ? action : ACTION_EXIT_MENUITEM;
}

#define RECENT_ITEM(name, n, flags)                                          \
    MENUITEM_FUNCTION_DYNTEXT_W_PARAM(name, ITEM_FLAG | (flags), recent_open,\
                                      (void *)(n), recent_name, recent_speak,\
                                      (void *)(n), recent_callback,          \
                                      Icon_Plugin_Item + (n))
RECENT_ITEM(recent_1, 0, MENU_ITEM_DIVIDER);
RECENT_ITEM(recent_2, 1, 0);
RECENT_ITEM(recent_3, 2, 0);
RECENT_ITEM(recent_4, 3, 0);
RECENT_ITEM(recent_5, 4, 0);
#define RECENT_ITEMS , &recent_1, &recent_2, &recent_3, &recent_4, &recent_5
#else
#define RECENT_ITEMS
#endif

MAKE_MENU(plugin_menu, ID2P(LANG_PLUGINS), &menu_callback,
          Icon_Plugin,
          &games_item, &apps_item, &demos_item BLUETOOTH_ITEM RECENT_ITEMS);
