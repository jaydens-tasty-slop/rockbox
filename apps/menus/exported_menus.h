/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2006 Jonathan Gordon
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
#ifndef _EXPORTED_MENUS_H
#define _EXPORTED_MENUS_H

#include "menu.h"
/* not needed for plugins */
#ifndef PLUGIN 

extern const struct menu_item_ex 
        display_menu,               /* display_menu.c   */
        playback_settings,          /* playback_menu.c  */
#ifdef HAVE_RECORDING
        recording_settings,         /* recording_menu.c */
        recording_settings_menu,
        peak_meter_menu,            /* also used from within recording_menu */
#endif
        sound_settings,             /* sound_menu.c     */
        settings_menu_item,         /* settings_menu.c  */
        bookmark_settings_menu,
        playlist_settings,          /* playlist_menu.c  */
        viewer_settings_menu,       /* playlist_menu.c  */
        equalizer_menu,             /* eq_menu.c        */
#ifdef AUDIOHW_HAVE_EQ
        audiohw_eq_tone_controls,   /* audiohw_eq_menu.c */
#endif
        radio_settings_menu,        /* radio_menu.c     */
        theme_menu;                 /* theme_menu.c     */
#ifdef HAVE_BLUETOOTH
extern const struct menu_item_ex
        bluetooth_menu;             /* bluetooth_menu.c */
#endif

struct browse_folder_info {
    const char* dir;
    int show_options;
};
/* HAVE_COVERS_QUESTION: the database updated or built anew because the user
 * asked for it. If albums came with it, asks whether to make their covers.
 * Returns 0, or the GO_TO_... that Covers was left for. */
int database_build(bool rebuild);
int browse_folder(void *param); /* in theme_menu.c as it is mostly used there */
/* browse_folder()'s items' flags. With the edges' swipes (the gestures), Home
 * and Now Playing taken in the browser leave the menu that opened it, as
 * from the menu's own list; else they went back to the menu */
#ifdef HAVE_TOUCH_GESTURES
#define BROWSE_FOLDER_FLAGS MENU_FUNC_CHECK_RETVAL
#else
#define BROWSE_FOLDER_FLAGS 0
#endif

#endif /* ! PLUGIN */
#endif /*_EXPORTED_MENUS_H */
