/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The reference tone. The microphone must be off while it plays. */
#ifndef TUNER_TONE_H
#define TUNER_TONE_H

void tone_start(int millihertz);
void tone_stop(void);

#endif
