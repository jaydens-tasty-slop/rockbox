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
/* Reads books (.epub) and plain text files (.txt, .md, .nfo). */
#include "plugin.h"
#include "reader_screens.h"
#if (defined(SL6801_CHIP) && SL6801_CHIP == 6806) || \
    (defined(YP3_VARIANT_T28M) && defined(YP3_DEV))
#define TEXTS_STAY_ENGLISH      /* no memory for others */
#endif
#include "plugintexts/reader_english.h"
#include "lib/np_sheet_none.h"

UI_STRIP_ROWS(8);                   /* unpacking a chapter needs the memory */

#ifdef READER_PICTURES
static bool shows_picture;          /* once the reader has left */
#endif

static void leave(enum plugin_status status)
{
    /* There is no time for a message when the player switches off. */
    if (!page_save() && status == PLUGIN_OK)
        ui_splash(HZ, ui_tr(READER_PLACE_NOT_SAVED));
    if (status == PLUGIN_POWEROFF)
        return;                     /* it may still fail, and the book go on */
#ifdef READER_PICTURES
    shows_picture = book_state() == BOOK_SHOWS_PICTURE;
#endif
    book_close();
    fonts_unload();
}

#ifdef READER_PICTURES
#define IMAGE_VIEWER  VIEWERS_DIR "/imageviewer.rock"
#define COME_BACK     "-resume"     /* our parameter after a picture */

static void open_last_book(void)
{
    struct recent_book last;

    if (recent_get(0, &last))
        book_open(last.path);
}

/* The viewer shows only this picture, and then starts us again. */
static enum plugin_status show_picture(void)
{
    char parameter[MAX_PATH];

    rb->snprintf(parameter, sizeof(parameter), "%s\t" PLUGIN_APPS_DIR "/reader.rock",
                 book_picture());
    return rb->plugin_open(IMAGE_VIEWER, parameter);
}
#endif

enum plugin_status plugin_start(const void *parameter)
{
    struct ui_app reader = {
        .name = "reader", .first = parameter ? &page_screen : &library_screen,
        .leave = leave, .uses_plugin_buffer = true, .texts = &reader_texts };

    reader_settings_load();
#ifdef READER_PICTURES
    book_forget_picture();
    if (parameter && !rb->strcmp(parameter, COME_BACK))
        open_last_book();
    else
#endif
    if (parameter)
        book_open(parameter);
    enum plugin_status status = ui_run(&reader);
#ifdef READER_PICTURES
    if (status == PLUGIN_OK && shows_picture)
        return show_picture();
#endif
    return status;
}
