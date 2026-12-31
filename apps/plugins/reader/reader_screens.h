/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 The Rockbox YP3 port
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
/* The reader's screens. */
#ifndef READER_SCREENS_H
#define READER_SCREENS_H

#include "lang.h"
#include "lib/ui/ui.h"
#include "plugintexts/reader.h"
#include "book.h"
#include "fonts.h"
#include "reader_storage.h"

extern const struct ui_screen library_screen;       /* the recent books */
extern const struct ui_screen page_screen;          /* the open book */
extern const struct ui_screen contents_screen;
extern const struct ui_screen links_screen;         /* those on the page */
extern const struct ui_screen marks_screen;         /* bookmarks */
extern const struct ui_screen words_screen;         /* one word at a time */
/* It went back to the page only to open a chapter. */
extern bool words_go_on;
extern const struct ui_screen go_to_screen;
extern const struct ui_screen text_screen;          /* font, size, spacing */
extern const struct ui_screen font_screen;          /* over it */

/* Goes to the link that starts at this place of the text. */
void page_follow_link(uint32_t at);
/* The font for the open book: text shown as it is has one of its own. */
struct font_choice *page_font_choice(void);
/* Falls back to the player's font if this one leaves too few open files. */
void page_load_font(int family, int size);
/* Loads the font of the settings and lays the page out for it. */
void page_apply_settings(void);
/* Notes the open book in the recent ones and saves its place. False if the
 * card couldn't take it. */
bool page_save(void);

#endif
