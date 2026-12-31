/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the wheels and set_clock.c use of plugin.h, for a player with keys */
#ifndef TEST_WHEELS_PLUGIN_H
#define TEST_WHEELS_PLUGIN_H

#include "../shapes/plugin.h"
#undef HAVE_TOUCHSCREEN

#define CONFIG_RTC 1

struct user_settings { int timeformat; };
struct wheels_api {
    struct user_settings *global_settings;
    int (*snprintf)(char *, size_t, const char *, ...);
    size_t (*strlcpy)(char *, const char *, size_t);
    int (*strncmp)(const char *, const char *, size_t);
    int (*atoi)(const char *);
};
extern const struct wheels_api wheels_api;
#define rb (&wheels_api)

#endif
