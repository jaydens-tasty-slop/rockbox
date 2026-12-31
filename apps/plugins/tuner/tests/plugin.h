/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What tone.c uses of plugin.h */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ARRAYLEN(a) (sizeof(a) / sizeof((a)[0]))
#define MIN(a, b) ((a) < (b) ? (a) : (b))

typedef void (*get_more_t)(const void **start, size_t *size);
struct mixer_play_cbs { get_more_t get_more; };
enum { PCM_MIXER_CHAN_PLAYBACK };

struct test_api {
    void (*mixer_channel_stop)(int channel);
    unsigned (*mixer_get_frequency)(void);
    void (*pcmbuf_fade)(bool fade, bool in);
    void (*mixer_channel_play_data)(int channel,
                                    const struct mixer_play_cbs *callbacks,
                                    const void *start, size_t size);
};
extern const struct test_api *rb;
