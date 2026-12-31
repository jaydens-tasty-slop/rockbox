/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the simulator's microphone hears: tones as listed in tuner_test.txt in
 * PLUGIN_DATA_DIR, one a line, over and over:
 *
 *     MILLIHERTZ MILLISECONDS
 *
 * 0 is silence. Without the file it is a guitar string being tuned. */
#ifndef TUNER_TEST_SOUND_H
#define TUNER_TEST_SOUND_H

#include <stdint.h>

void test_sound_read(int16_t *samples, int count, unsigned rate);

#endif
