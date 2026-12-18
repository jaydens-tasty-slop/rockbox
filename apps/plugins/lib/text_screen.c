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
#include "lib/key_words.h"
#include "lib/text_screen.h"

#if CONFIG_KEYPAD == TS28_PAD
/* 240x320 at ~160 dpi: the system font is too small to read, and the
 * touch players' texts are longer */
#define TEXT_SCREEN_FONT  FONT_UI
#define TEXT_SCREEN_CHARS 512
#define TEXT_SCREEN_WORDS 128
#else
#define TEXT_SCREEN_FONT  FONT_SYSFIXED  /* a full screen of text fits */
/* a screenful: the YP3-V's welcome is ~260 characters in ~60 words */
#define TEXT_SCREEN_CHARS 320
#define TEXT_SCREEN_WORDS 80
#endif

/* Draws TEXT; with WAIT_ANY, waits for a key. True if USB was connected */
static bool show(const char *text, bool wait_any)
{
    static char newline[] = "";   /* display_text's line break */
    char buf[TEXT_SCREEN_CHARS];
    char *words[TEXT_SCREEN_WORDS];
    unsigned short n = 0;
    char *p = buf;
    bool usb;

    if (menu_key_words(text, buf, sizeof(buf)) != buf)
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

    rb->lcd_setfont(TEXT_SCREEN_FONT);
    usb = display_text(n, words, NULL, NULL, wait_any);
    rb->lcd_setfont(FONT_UI);
    return usb;
}

/* The keys that dismissed the screen are still down: wait for their
 * release, then drop them and their release events */
static bool drain(bool usb)
{
    while (!usb && rb->button_status() != BUTTON_NONE)
        rb->sleep(HZ / 50);
    rb->button_clear_queue();
    return usb;
}

bool text_screen(const char *text)
{
    return drain(show(text, true));
}

enum text_screen_result text_screen_keys(const char *text, int keys, int alt,
                                        int timeout)
{
    long end = *rb->current_tick + timeout;
    enum text_screen_result res = TEXT_SCREEN_TIMEOUT;

    if (show(text, false))
        res = TEXT_SCREEN_USB;
    while (res == TEXT_SCREEN_TIMEOUT && TIME_BEFORE(*rb->current_tick, end)) {
        int button = rb->button_get_w_tmo(end - *rb->current_tick);

        if (rb->default_event_handler(button) == SYS_USB_CONNECTED)
            res = TEXT_SCREEN_USB;
        else if (button != BUTTON_NONE && !IS_SYSEVENT(button)
                 && !(button & (BUTTON_REL | BUTTON_MULTIMEDIA))
                 && ((button & keys) == keys || (button & alt)))
            res = TEXT_SCREEN_KEYS;
    }
    drain(res == TEXT_SCREEN_USB);
    return res;
}

bool exit_hint(const char *hint)
{
    char text[TEXT_SCREEN_CHARS];

    rb->snprintf(text, sizeof(text), "%s\n\nPress any key to start.", hint);
    return text_screen(text);
}
