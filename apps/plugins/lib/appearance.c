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

#include "appearance.h"

/* one word, shared by every app that uses this (configfile keeps a file
 * beside each plugin, so not that) */
#define APPEARANCE_FILE PLUGIN_DATA_DIR "/appearance.txt"

static const char *const names[] = { "theme", "light", "dark" };

enum appearance appearance_get(void)
{
    char buf[8];
    int fd = rb->open(APPEARANCE_FILE, O_RDONLY);
    int n = fd >= 0 ? rb->read(fd, buf, sizeof(buf) - 1) : 0;

    if (fd >= 0)
        rb->close(fd);
    buf[n > 0 ? n : 0] = '\0';
    for (int i = APPEARANCE_LIGHT; i <= APPEARANCE_DARK; i++)
        if (!rb->strncmp(buf, names[i], rb->strlen(names[i])))
            return i;
    return APPEARANCE_THEME;
}

void appearance_set(enum appearance a)
{
    if (a == APPEARANCE_THEME) {
        rb->remove(APPEARANCE_FILE);
        return;
    }
    int fd = rb->open(APPEARANCE_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) {
        rb->fdprintf(fd, "%s\n", names[a]);
        rb->close(fd);
    }
}

bool appearance_dark(void)
{
    switch (appearance_get()) {
    case APPEARANCE_LIGHT:
        return false;
    case APPEARANCE_DARK:
        return true;
    default:
        break;
    }
#ifdef HAVE_LCD_COLOR
    unsigned bg = rb->global_settings->bg_color;
    return RGB_UNPACK_RED(bg) * 3 + RGB_UNPACK_GREEN(bg) * 6 +
           RGB_UNPACK_BLUE(bg) < 128 * 10;
#else
    return false;
#endif
}

bool appearance_menu(void)
{
    MENUITEM_STRINGLIST(menu, "Appearance", NULL,
                        "Follow the theme", "Light", "Dark");
    int was = appearance_get(), sel = was;
    int r = rb->do_menu(&menu, &sel, NULL, false);

    if (r < 0 || r == was)
        return false;
    appearance_set(r);
    return true;
}
