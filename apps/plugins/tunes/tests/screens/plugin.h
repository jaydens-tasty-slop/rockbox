/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the app, its player and the play screen use of plugin.h; player.c is
 * behind it */
#ifndef TEST_SCREENS_PLUGIN_H
#define TEST_SCREENS_PLUGIN_H

#include <fcntl.h>
#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

#define HZ 100
#define MAX_PATH 260
#define LCD_WIDTH 240
#define LCD_HEIGHT 320
#define HAVE_TOUCHSCREEN
#define HAVE_NO_VOICE
#define DEFAULT_STACK_SIZE 0x400
#define INPUT_SRC_CAPS 0
#define ATTR_DIRECTORY 0x10
#define IF_PRIO(...)
#define IF_COP(...)
#define ARRAYLEN(a) (sizeof(a) / sizeof((a)[0]))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define TIME_BEFORE(a, b) ((long)(a) - (long)(b) < 0)
#define ALIGN_BUFFER(memory, size, alignment) do { \
    size_t past = -(uintptr_t)(memory) % (alignment); \
    (memory) = (void *)((char *)(memory) + past); \
    (size) -= past; \
} while (0)

/* the C library's may be a macro, which rb->... can't be */
#undef strrchr

enum plugin_status { PLUGIN_OK, PLUGIN_ERROR };
enum { PCM_MIXER_CHAN_PLAYBACK };
enum { SOUND_VOLUME };

typedef uint16_t fb_data;
struct dirent { char d_name[32]; };
struct dirinfo { unsigned attribute; };
typedef struct { int next; } DIR;
struct user_settings { int volume, timeformat; };

typedef void (*pcm_play_callback_type)(const void **start, size_t *size);
struct mixer_play_cbs { pcm_play_callback_type get_more; };

struct plugin_api {
    long *current_tick;
    struct user_settings *global_status, *global_settings;

    int (*open)(const char *path, int flags, ...);
    int (*close)(int file);
    ssize_t (*read)(int file, void *data, size_t size);
    ssize_t (*write)(int file, const void *data, size_t size);
    bool (*file_exists)(const char *path);
    DIR *(*opendir)(const char *path);
    struct dirent *(*readdir)(DIR *directory);
    int (*closedir)(DIR *directory);
    struct dirinfo (*dir_get_info)(DIR *directory, struct dirent *entry);

    int (*snprintf)(char *text, size_t size, const char *format, ...);
    size_t (*strlen)(const char *text);
    size_t (*strlcpy)(char *to, const char *from, size_t size);
    char *(*strrchr)(const char *text, int c);
    int (*strcmp)(const char *one, const char *other);
    int (*strcasecmp)(const char *one, const char *other);
    int (*rand)(void);
    void (*srand)(unsigned seed);
    void (*qsort)(void *items, size_t count, size_t size,
                  int (*compare)(const void *, const void *));

    unsigned (*create_thread)(void (*run)(void), void *stack, size_t size,
                              unsigned flags, const char *name);
    void (*thread_wait)(unsigned thread);
    void (*yield)(void);
    void (*sleep)(int ticks);

    int (*audio_status)(void);
    void (*audio_stop)(void);
    void (*talk_force_shutup)(void);
    void *(*plugin_get_audio_buffer)(size_t *size);
    void (*pcmbuf_fade)(bool fade, bool in);
    unsigned (*mixer_get_frequency)(void);
    void (*mixer_channel_play_data)(int channel,
                                    const struct mixer_play_cbs *callbacks,
                                    const void *start, size_t size);
    void (*mixer_channel_play_pause)(int channel, bool play);
    void (*mixer_channel_stop)(int channel);
    size_t (*mixer_channel_get_bytes_waiting)(int channel);
    int (*sound_val2phys)(int setting, int value);
    const char *(*sound_unit)(int setting);

    bool (*is_backlight_on)(bool ignore_always_off);
    void (*reset_poweroff_timer)(void);
    bool (*yesno_pop_confirm)(const char *question);
    void (*splash)(int ticks, const char *text);
};
extern const struct plugin_api *rb;

#endif
