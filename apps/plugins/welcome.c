/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 Jayden Milne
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
#include "plugin.h"
#include "lib/text_screen.h"

/* main.c's boot hook starts this with AUTOROCK_ARG (target config) on
 * every boot: it shows once per release, and the marker holds the version
 * it was shown for. Opened from Apps, it always shows. */
#define WELCOME_SEEN     PLUGIN_APPS_DATA_DIR "/welcome.seen"

static const char welcome_text[] =
    "Welcome to Unofficial Rockbox\n\n"
    "Home: Up + Left (YP3-S: Up + Right)\n\n"
    "To change the look: Settings > Theme Settings > Browse Theme Files\n\n"
    "Report bugs to rockslop.jayd.ml\n\n"
    "Press any key";

static bool seen(void)
{
    char version[64];
    int fd = rb->open(WELCOME_SEEN, O_RDONLY);
    int len;

    if (fd < 0)
        return false;
    len = rb->read_line(fd, version, sizeof(version));
    rb->close(fd);
    return len > 0 && !rb->strcmp(version, rb->rbversion);
}

static void mark_seen(void)
{
    int fd = rb->open(WELCOME_SEEN, O_WRONLY | O_CREAT | O_TRUNC, 0666);

    if (fd < 0)
        return;
    rb->fdprintf(fd, "%s\n", rb->rbversion);
    rb->close(fd);
}

enum plugin_status plugin_start(const void *parameter)
{
    bool boot = parameter && !rb->strcmp(parameter, AUTOROCK_ARG);
    bool usb;

    if (boot && seen())
        return PLUGIN_OK;
    /* A boot with the cable in (straight after an install) goes into USB
     * mode: leave the cable to the UI and show this on a later boot */
    if (boot && rb->usb_inserted())
        return PLUGIN_OK;
    usb = text_screen(welcome_text);
    if (boot && !usb)
        mark_seen();
    return usb ? PLUGIN_USB_CONNECTED : PLUGIN_OK;
}
