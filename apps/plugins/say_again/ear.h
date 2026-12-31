/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The microphone, as blocks of single samples at half the rate it records
 * at: a voice needs no more. */
#ifndef SAY_AGAIN_EAR_H
#define SAY_AGAIN_EAR_H

#include "phrase.h"

#if defined(HAVE_RECORDING) && defined(HAVE_MIC_IN)
#define HAVE_EAR 1
#else
#define HAVE_EAR 0
#endif

#if HAVE_EAR

/* What it needs, in bytes, aligned as rb->plugin_get_audio_buffer() gives */
#define EAR_MEMORY (17 * 1024)
void ear_init(void *memory);
/* Samples a second */
int ear_rate(void);

void ear_open(void);
void ear_close(void);
/* The next block; false: none is ready */
bool ear_read(int16_t block[PHRASE_BLOCK]);

#endif
#endif
