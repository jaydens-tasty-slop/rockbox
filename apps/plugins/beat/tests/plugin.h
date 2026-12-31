/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What Metronome's engine uses of plugin.h; output.c is behind it */
#ifndef TEST_PLUGIN_H
#define TEST_PLUGIN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define ARRAYLEN(a) (sizeof(a) / sizeof((a)[0]))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define HZ 100
#define MIX_AMP_UNITY 65536
#define MIX_FRAME_SAMPLES 256

enum { PCM_MIXER_CHAN_BEEP };
enum { CHANNEL_STOPPED, CHANNEL_PLAYING };

struct mixer_play_cbs {
    void (*get_more)(const void **start, size_t *size);
    void (*sampr_changed)(uint32_t new_rate);
};

struct test_api {
    long *current_tick;
    void (*pcm_play_lock)(void);
    void (*pcm_play_unlock)(void);
    unsigned (*mixer_get_frequency)(void);
    void (*mixer_channel_set_amplitude)(int channel, unsigned amplitude);
    void (*mixer_channel_play_data)(int channel,
                                    const struct mixer_play_cbs *callbacks,
                                    const void *start, size_t size);
    void (*mixer_channel_stop)(int channel);
    int (*mixer_channel_status)(int channel);
    size_t (*mixer_channel_get_bytes_waiting)(int channel);
};
extern const struct test_api *rb;

#endif
