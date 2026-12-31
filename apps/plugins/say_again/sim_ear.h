/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The simulator's microphone: PLUGIN_DATA_DIR/say_again_mic.wav, 22050
 * samples a second, one channel. Time in it goes on only while the ear is
 * open; after its end there is silence. */
#ifndef SAY_AGAIN_SIM_EAR_H
#define SAY_AGAIN_SIM_EAR_H

#include "plugin.h"

void sim_ear_read(int16_t *samples, int count);
/* Start PLUGIN_DATA_DIR/say_again_music.mp3 if it is there */
void sim_play_music(void);

#endif
