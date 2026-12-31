/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the simulated camera sees and hears: a bay with a lighthouse. Its lamp
 * flashes and a tone sounds at the start of every second, which shows whether
 * the two stay together in a video. */
#ifndef CAMERA_SIM_SCENE_H
#define CAMERA_SIM_SCENE_H

#include "plugin.h"

/* A row of the picture, in the LCD's own pixels */
void scene_row(fb_data *pixels, int y, int width, int height,
               int milliseconds);
/* The sample at a time in 1/16000 s */
int scene_sound(uint32_t sample);
#define SCENE_SOUND_RATE 16000

#endif
