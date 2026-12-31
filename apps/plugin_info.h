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
#ifndef _PLUGIN_INFO_H_
#define _PLUGIN_INFO_H_

#include <stdbool.h>
#include <stdint.h>
#include "config.h"

/* What a .rock says about itself to the plugin lists, at the file's end
 * (tools/pluginfo.pl adds it): the icons it has, smallest first, then a
 * struct plugin_info. It isn't part of the loaded plugin, and a plugin
 * without one works and is listed by its file name. */

/* the icons' sizes; bit n of plugin_info.icons is the nth */
#define PLUGIN_ICON_SIZES       { 12, 16, 24 }
#define PLUGIN_ICON_MAX         24
/* in plugin_info.icons: they are its folder's, as are its neighbours' */
#define PLUGIN_ICONS_FOLDER     0x80

enum plugin_input {
    PLUGIN_INPUT_UNKNOWN,
    PLUGIN_INPUT_TOUCH,         /* made for touch */
    PLUGIN_INPUT_PAD,           /* plays well on the on-screen pad */
    PLUGIN_INPUT_KEYS,          /* made for a player with keys */
};

struct plugin_info {
    char name[40];              /* English, UTF-8, NUL-terminated */
    uint8_t input;              /* enum plugin_input */
    uint8_t icons;
    uint16_t size;              /* of the icons and this struct, bytes */
    char magic[4];              /* "RBPI" */
};

struct plugin_icon {
    uint8_t palette[16][4];     /* R, G, B, A */
    uint8_t pixels[PLUGIN_ICON_MAX * PLUGIN_ICON_MAX / 2];
                                /* rows from the top, two to a byte, the
                                 * left one in the low half */
};
#define PLUGIN_ICON_BYTES(px)   (sizeof(((struct plugin_icon *)0)->palette) \
                                 + (px) * (px) / 2)

/* the info at the end of an open .rock; false if it has none */
bool plugin_info_read(int fd, struct plugin_info *info);

/* the plugin's icon at px, one of PLUGIN_ICON_SIZES; returns its
 * plugin_info.icons, or 0 if it has none that size */
unsigned plugin_info_read_icon(const char *path, int px, struct plugin_icon *icon);

#endif /* _PLUGIN_INFO_H_ */
