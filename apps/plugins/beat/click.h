/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The sounds. They are worked out sample by sample while they play: that
 * takes a few multiplications, no memory, and fits every sample rate. */
#ifndef BEAT_CLICK_H
#define BEAT_CLICK_H

#include <stdint.h>

enum click_sound {
    SOUND_WOOD, SOUND_BELL, SOUND_BEEP, SOUND_LOUD, SOUND_COUNT
};

enum click_kind { CLICK_ACCENT, CLICK_NORMAL, CLICK_DIVISION, CLICK_KINDS };

/* Work out the tones for a sample rate. Call before the first click and when
 * the rate or the sound changes. */
void click_prepare(enum click_sound sound, unsigned rate);

/* Start a click at the next frame rendered. `gain`: 0..1024, 256 is full
 * loudness and more than that is cut off at the top. */
void click_start(enum click_kind kind, int gain);

/* Write `count` stereo frames: the click that is sounding, or silence */
void click_render(int16_t *frames, int count);

#endif
