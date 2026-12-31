/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What ui_text.c uses of plugin.h, for a small screen with few colours */
#ifndef TEST_TEXT_PLUGIN_H
#define TEST_TEXT_PLUGIN_H

#include "../shapes/plugin.h"
#undef HAVE_TOUCHSCREEN
#undef LCD_WIDTH
#undef LCD_HEIGHT
#define LCD_WIDTH 128
#define LCD_HEIGHT 160
#define HAVE_LCD_PALETTE

struct font { int height; };

struct text_api {
    struct font *(*font_get)(int font);
    int (*font_getstringsize)(const char *text, int *width, int *height,
                              int font);
    int (*font_measurestring)(const char *text, size_t most_bytes,
                              size_t most_width, int *width, int *height,
                              int font);
    int (*snprintf)(char *text, size_t size, const char *format, ...);
    size_t (*strlen)(const char *text);
    char *(*strchr)(const char *text, int character);
};
extern const struct text_api text_api;
#define rb (&text_api)

#endif
