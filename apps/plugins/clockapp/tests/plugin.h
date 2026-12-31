/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the files under test use of plugin.h: a player in player.c, whose clock
 * and ticks a test moves on. */
#ifndef TEST_PLUGIN_H
#define TEST_PLUGIN_H

#include <fcntl.h>
#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <time.h>
#include "lang.h"

#define HZ 100
#define CONFIG_RTC 1
#define PLUGIN_APPS_DATA_DIR ""
#define ARRAYLEN(a) (sizeof(a) / sizeof((a)[0]))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define TIME_BEFORE(a, b) ((long)((a) - (b)) < 0)

struct user_settings { int timeformat; };       /* 1: 12 hours */

struct test_api {
    struct tm *(*get_time)(void);
    time_t (*mktime)(struct tm *time);
    long *current_tick;
    struct user_settings *global_settings;
    const char *(*str)(int id);
    uint32_t (*crc_32)(const void *data, uint32_t size, uint32_t crc);
    int (*snprintf)(char *to, size_t size, const char *format, ...);
    size_t (*strlen)(const char *text);
    char *(*strcpy)(char *to, const char *from);
    size_t (*strlcpy)(char *to, const char *from, size_t size);
    size_t (*strlcat)(char *to, const char *from, size_t size);
    void (*beep_play)(unsigned frequency, unsigned duration, unsigned volume);
    void (*backlight_on)(void);
};
extern const struct test_api *rb;

#endif
