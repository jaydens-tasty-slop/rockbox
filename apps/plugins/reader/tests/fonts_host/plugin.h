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
/* As much of the plugin API as fonts.c uses, for fonts_test.c. */
#ifndef FONTS_HOST_PLUGIN_H
#define FONTS_HOST_PLUGIN_H

#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ARRAYLEN(a) (sizeof(a) / sizeof((a)[0]))
#define FONT_DIR    "/.rockbox/fonts"
#define FONT_UI     0

typedef uint32_t ucschar_t;

struct font
{
    int height;
    int depth;
    int defaultchar;
};

struct plugin_api
{
    int (*font_get_width)(struct font *font, uint32_t character);
    struct font *(*font_get)(int id);
    int (*font_load)(const char *path);
    void (*font_unload)(int id);
    bool (*file_exists)(const char *path);
    void *(*memset)(void *to, int value, size_t size);
    int (*snprintf)(char *to, size_t size, const char *format, ...);
    const unsigned char *(*font_get_bits)(struct font *font, ucschar_t character);
    int (*font_measurestring)(const unsigned char *text, size_t max_bytes, size_t max_width,
                              int *width, int *height, int font);
    const unsigned char *(*utf8decode)(const unsigned char *text, ucschar_t *character);
};
extern const struct plugin_api *rb;

#endif
