/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The sound of the last moments, up to what is playing now. The source
 * appends to it, also from an interrupt. */
#ifndef VISUALIZER_SAMPLES_H
#define VISUALIZER_SAMPLES_H

#include "plugin.h"

#define CHANNELS        2

/* How much is kept: 46 ms at 44.1 kHz, or half of that where plugins have
 * 64 KiB. The spectrum is made from all of it. */
#define SAMPLE_BITS     (PLUGIN_BUFFER_SIZE > 0x10000 ? 11 : 10)
#define SAMPLE_FRAMES   (1 << SAMPLE_BITS)

struct frame { int16_t channel[CHANNELS]; };     /* left, right */

void samples_append(const struct frame *frames, int count);
void samples_append_silence(int count);

/* Copy the newest `count` frames (at most SAMPLE_FRAMES), oldest first */
void samples_read(struct frame *frames, int count);

/* Of one channel: the sum of its samples' squares, and the largest */
struct loudness { int64_t squares; int peak; };

/* Of every frame that came since the last call, also when that is more than
 * is kept. Returns how many they were. */
int samples_take_loudness(struct loudness loudness[CHANNELS]);

/* Room to work, for the view on screen: one moment's frames, the transform's
 * samples or bins, a row of pixels on its way to the screen. An update
 * finds nothing here from the last one. */
union workspace {
    struct frame frames[SAMPLE_FRAMES];
    int32_t samples[SAMPLE_FRAMES];
    fb_data pixels[LCD_WIDTH];
};
extern union workspace workspace;

#endif
