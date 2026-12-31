/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What ui_speech.c uses of plugin.h, for a player with a voice whose display
 * goes off itself */
#ifndef TEST_SPEECH_PLUGIN_H
#define TEST_SPEECH_PLUGIN_H

#include "../shapes/plugin.h"
#undef HAVE_NO_VOICE
#undef HAVE_TOUCHSCREEN
#define HAVE_LCD_ENABLE

#define TIME_AFTER(a, b)  ((long)((b) - (a)) < 0)
#define TIME_BEFORE(a, b) TIME_AFTER(b, a)

struct user_settings { bool talk_menu; };
struct speech_api {
    volatile long *current_tick;
    struct user_settings *global_settings;
    size_t (*strlcpy)(char *, const char *, size_t);
    size_t (*strlen)(const char *);
    void *(*memset)(void *, int, size_t);
};
extern const struct speech_api speech_api;
#define rb (&speech_api)

#endif
