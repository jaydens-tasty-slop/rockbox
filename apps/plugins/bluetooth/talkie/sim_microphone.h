/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the simulator hears: a file on its card, 44.1 kHz, mono, 16 bits, no
 * header, named by the environment variable ROCKIE_MICROPHONE
 * ("/microphone.raw"). It starts when the talk screen opens and is played
 * once; without a file there is silence. */
#ifndef TALKIE_SIM_MICROPHONE_H
#define TALKIE_SIM_MICROPHONE_H

#include "plugin.h"

#ifdef SIMULATOR
void sim_microphone_open(void);
void sim_microphone_close(void);
/* false: that is all there is up to now */
bool sim_microphone_next(int16_t *sample);
#endif

#endif
