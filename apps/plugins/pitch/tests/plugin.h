/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What Pitch & Speed uses of plugin.h; player_stub.c is behind it */
#ifndef TEST_PLUGIN_H
#define TEST_PLUGIN_H

#include <ctype.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <strings.h>

#define HZ 100
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define TIME_AFTER(a, b) ((long)(b) - (long)(a) < 0)

#define AUDIO_STATUS_PLAY  1
#define AUDIO_STATUS_PAUSE 2

struct mp3entry {
    const char *title;
    char path[80];
    unsigned long elapsed, length;
};

struct user_settings {
    bool pitch_mode_semitone, pitch_mode_timestretch, timestretch_enabled;
};

struct test_api {
    long *current_tick;
    struct user_settings *global_settings;
    void (*pcmbuf_set_low_latency)(bool low);
    bool (*dsp_timestretch_available)(void);
    void (*dsp_timestretch_enable)(bool enable);
    int32_t (*dsp_get_timestretch)(void);
    void (*dsp_set_timestretch)(int32_t percent);
    int32_t (*sound_get_pitch)(void);
    void (*sound_set_pitch)(int32_t pitch);
    int (*settings_save)(void);
    unsigned (*sleep)(unsigned ticks);
    void (*splashf)(int ticks, const char *format, ...);
    struct mp3entry *(*audio_current_track)(void);
    int (*audio_status)(void);
    void (*audio_ff_rewind)(long position);
    void (*audio_pause)(void);
    void (*audio_resume)(void);
    char *(*strrchr)(const char *text, int c);
    char *(*strchr)(const char *text, int c);
    size_t (*strlen)(const char *text);
    size_t (*strlcpy)(char *to, const char *from, size_t size);
    int (*strcasecmp)(const char *one, const char *other);
    uint32_t (*crc_32)(const void *data, uint32_t size, uint32_t start);
};
extern const struct test_api *rb;

#endif
