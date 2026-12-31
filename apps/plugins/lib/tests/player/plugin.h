/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The part of the plugin API that the tested files use: a player with a
 * clock and a touchscreen of 240x320. */
#ifndef LIB_TEST_PLUGIN_H
#define LIB_TEST_PLUGIN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#define ARRAYLEN(array) (sizeof(array) / sizeof((array)[0]))

#define CONFIG_RTC 1
#define HAVE_TOUCHSCREEN
#define LCD_WIDTH  240
#define LCD_HEIGHT 320

enum plugin_status { PLUGIN_OK };

struct user_settings { int timeformat; };
struct plugin_api {
    size_t (*strlcpy)(char *, const char *, size_t);
    char *(*strrchr)(const char *, int);
    int (*strcasecmp)(const char *, const char *);
    int (*snprintf)(char *, size_t, const char *, ...);
    struct user_settings *global_settings;
};
extern const struct plugin_api *rb;

#endif
