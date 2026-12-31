/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What a .wav file holds, and its samples. No drawing and nothing of the
 * player's in here: files come from strangers, so this is tested on a PC
 * (tests/). */
#ifndef WAVEVIEW_WAVE_H
#define WAVEVIEW_WAVE_H

#include <stdbool.h>
#include <stdint.h>

/* Where the bytes come from */
struct wave_source {
    /* returns the bytes read: fewer at the end, 0 or less if it failed */
    int (*read_at)(void *context, uint32_t offset, void *buffer, int size);
    void *context;
    uint32_t size;
};

enum wave_status {
    WAVE_OK,
    WAVE_IS_OTHER,                      /* no .wav file */
    WAVE_IS_PACKED,                     /* compressed, or odd samples */
    WAVE_IS_EMPTY,
};

struct wave {
    uint32_t data_start;                /* bytes into the file */
    uint32_t frames;                    /* a sample of each channel */
    uint32_t rate;                      /* frames a second */
    int channels, bits;
    int sample_bytes, frame_bytes;
    bool is_float;
};

/* The most a frame takes */
#define WAVE_MOST_FRAME_BYTES 128

enum wave_status wave_open(struct wave *wave, const struct wave_source *source);

/* A frame in 16 bits for each of `lanes`: 2 for the first two channels, or
 * 1 for their mean */
void wave_read_frame(const struct wave *wave, const uint8_t *frame, int lanes,
                     int samples[2]);

uint32_t wave_milliseconds(const struct wave *wave, uint32_t frames);
uint32_t wave_frame_at(const struct wave *wave, uint32_t milliseconds);

#endif
