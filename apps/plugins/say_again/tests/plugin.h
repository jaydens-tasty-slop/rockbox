/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the conversation uses of plugin.h; player.c is behind it */
#ifndef TEST_PLUGIN_H
#define TEST_PLUGIN_H

#include <endian.h>
#include <fcntl.h>
#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/types.h>

/* the C library's is a macro, which rb->strrchr can't be */
#undef strrchr

#define HAVE_RECORDING
#define HAVE_MIC_IN
#define HZ 100
#define MAX_PATH 260
#define ARRAYLEN(a) (sizeof(a) / sizeof((a)[0]))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define CACHEALIGN_UP(address) (((address) + 31) & ~31)

#define MIX_AMP_UNITY 65536
#define MIX_FRAME_SAMPLES 256
#define SAMPR_TYPE_REC 0
#define REC_NUM_FREQ 1
#define IF_CNFN_NUM_(...)

enum { PCM_MIXER_CHAN_BEEP };
enum { CHANNEL_STOPPED, CHANNEL_PLAYING };
enum { AUDIO_SRC_PLAYBACK, AUDIO_SRC_MIC, AUDIO_GAIN_MIC };
enum { SRCF_PLAYBACK, SRCF_RECORDING };

struct mp3entry { unsigned long elapsed, offset; };
struct user_settings { int rec_mic_gain; char rec_directory[MAX_PATH]; };
struct mixer_play_cbs {
    void (*get_more)(const void **start, size_t *size);
};
typedef void (*record_callback)(void **start, size_t *size);

struct test_api {
    long *current_tick;
    struct user_settings *global_settings;
    const unsigned long *rec_freq_sampr;
    int (*rand)(void);
    unsigned (*sleep)(unsigned ticks);
    int (*strcmp)(const char *one, const char *other);
    char *(*strrchr)(const char *text, int c);
    size_t (*strlcpy)(char *to, const char *from, size_t size);
    int (*strcasecmp)(const char *one, const char *other);

    void *(*plugin_get_audio_buffer)(size_t *size);
    void (*plugin_release_audio_buffer)(void);
    struct mp3entry *(*audio_current_track)(void);
    void (*audio_play)(unsigned long elapsed, unsigned long offset);

    int (*round_value_to_list32)(unsigned long value,
                                 const unsigned long *list, int count,
                                 bool is_signed);
    void (*audio_set_output_source)(int source);
    void (*audio_set_input_source)(int source, unsigned flags);
    void (*audio_set_recording_gain)(int left, int right, int type);
    void (*pcm_init_recording)(void);
    void (*pcm_close_recording)(void);
    void (*pcm_record_data)(record_callback ready, void *status, void *start,
                            size_t size);
    void (*pcm_stop_recording)(void);

    unsigned (*mixer_get_frequency)(void);
    void (*mixer_set_frequency)(unsigned rate);
    void (*mixer_channel_set_amplitude)(int channel, unsigned amplitude);
    void (*mixer_channel_play_data)(int channel,
                                    const struct mixer_play_cbs *callbacks,
                                    const void *start, size_t size);
    void (*mixer_channel_stop)(int channel);
    int (*mixer_channel_status)(int channel);
    size_t (*mixer_channel_get_bytes_waiting)(int channel);

    int (*open)(const char *path, int flags, ...);
    int (*close)(int file);
    ssize_t (*write)(int file, const void *data, size_t size);
    off_t (*lseek)(int file, off_t offset, int whence);
    int (*remove)(const char *path);
    int (*mkdir)(const char *path);
    bool (*dir_exists)(const char *path);
    char *(*create_numbered_filename)(char *path, const char *folder,
                                      const char *prefix, const char *suffix,
                                      int digits);
};
extern const struct test_api *rb;

#endif
