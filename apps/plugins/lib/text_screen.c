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
#include "lib/display_text.h"
#include "lib/text_screen.h"

#define TEXT_SCREEN_CHARS 256
#define TEXT_SCREEN_WORDS 64

bool text_screen(const char *text)
{
    static char newline[] = "";   /* display_text's line break */
    char buf[TEXT_SCREEN_CHARS];
    char *words[TEXT_SCREEN_WORDS];
    unsigned short n = 0;
    char *p = buf;
    bool usb;

    rb->strlcpy(buf, text, sizeof(buf));
    while (*p && n < TEXT_SCREEN_WORDS) {
        if (*p == ' ') {
            *p++ = '\0';
        } else if (*p == '\n') {
            *p++ = '\0';
            words[n++] = newline;
        } else {
            words[n++] = p;
            while (*p && *p != ' ' && *p != '\n')
                p++;
        }
    }

    rb->lcd_setfont(FONT_SYSFIXED);   /* a full screen of text fits */
    usb = display_text(n, words, NULL, NULL, true);
    rb->lcd_setfont(FONT_UI);

    /* The key that dismissed the screen is still down: wait for its
     * release, then drop it and its release event */
    while (!usb && rb->button_status() != BUTTON_NONE)
        rb->sleep(HZ / 50);
    rb->button_clear_queue();
    return usb;
}

bool exit_hint(const char *hint)
{
    char text[TEXT_SCREEN_CHARS];

    rb->snprintf(text, sizeof(text), "%s\n\nPress any key to start.", hint);
    return text_screen(text);
}
