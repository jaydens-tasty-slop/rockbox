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

/* What dismisses the screen. Each player's words for Home come from its
 * keymap (key_text()). */
#ifdef HAVE_TOUCHSCREEN
/* Home is a stroke from the edge, which a plugin doesn't get as one key:
 * a tap continues */
#define CONTINUE_KEYS    BUTTON_TOUCHSCREEN
#define CONTINUE_ALT     0
#define CONTINUE_TEXT    "Tap to continue."
#else
/* Home (keymap-yp3.c), and only Home, to teach it: Up + Left (the YP3-S's
 * Up + Right reads as it too), or a tap of on/off where a board has that key
 * (the TS17, which can't press the chord, and the YP3-V), or the YP3-B27's
 * Menu key, which plugins get as a game controller's */
#define CONTINUE_KEYS    (BUTTON_UP | BUTTON_LEFT)
#if defined(YP3_SL6801) && defined(HAVE_BLUETOOTH_HID)
#define CONTINUE_ALT     (BUTTON_POWER | BUTTON_PAD_MENU)
#elif defined(BUTTON_POWER)
#define CONTINUE_ALT     BUTTON_POWER
#else
#define CONTINUE_ALT     0
#endif
#define CONTINUE_TEXT    "Press Home to continue."
#endif
/* Nobody is held up by it: it goes after this, and shows again next boot */
#define WELCOME_TIMEOUT  (30 * HZ)

static const char welcome_text[] =
    "Welcome to Unofficial Rockbox\n\n"
    "%s\n\n"
    "To change the look: Settings > Theme Settings > Browse Theme Files\n\n"
    "Report bugs to rockslop.jayd.ml\n\n"
    CONTINUE_TEXT;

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
#ifdef AUTOROCK_ARG
    bool boot = parameter && !rb->strcmp(parameter, AUTOROCK_ARG);
#else
    bool boot = false;      /* no boot hook in dev and simulator builds */
    (void)parameter;
#endif
    enum text_screen_result res;
    const char *home = rb->key_text(KEY_TEXT_WELCOME);
    char text[sizeof(welcome_text) + 128];

    if (boot && (!*home || seen()))     /* a player with no words has no need */
        return PLUGIN_OK;
    /* A boot with the cable in (straight after an install) goes into USB
     * mode: leave the cable to the UI and show this on a later boot */
    if (boot && rb->usb_inserted())
        return PLUGIN_OK;
#ifdef HAVE_TOUCHSCREEN
    rb->touchscreen_set_mode(TOUCHSCREEN_POINT);   /* a tap anywhere */
#endif
    rb->snprintf(text, sizeof(text), welcome_text, home);
    res = text_screen_keys(text, CONTINUE_KEYS, CONTINUE_ALT, WELCOME_TIMEOUT);
    if (boot && res == TEXT_SCREEN_KEYS)
        mark_seen();
    return res == TEXT_SCREEN_USB ? PLUGIN_USB_CONNECTED : PLUGIN_OK;
}
