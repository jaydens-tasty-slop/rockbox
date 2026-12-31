/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Notices when someone starts and stops speaking, and keeps what was said. */
#ifndef SAY_AGAIN_PHRASE_H
#define SAY_AGAIN_PHRASE_H

#include "voices.h"

/* What phrase_hear() is given at a time: 23 ms at 22050 samples a second */
#define PHRASE_BLOCK 512

/* How loud one has to speak */
enum sensitivity { HEARS_LITTLE, HEARS_NORMAL, HEARS_MUCH, SENSITIVITIES };
void phrase_set_sensitivity(enum sensitivity sensitivity);

/* `memory` for `room` samples. The last phrase is forgotten. */
void phrase_init(int16_t *memory, int room, int rate);
/* Wait for the next. The last one stays until that begins. */
void phrase_wait(void);

enum hearing { HEARING_NOTHING, HEARING_SPEECH, HEARING_COMPLETE };
enum hearing phrase_hear(const int16_t block[PHRASE_BLOCK]);

/* How loud it is, compared with what counts as speech: 0..100 */
int phrase_loudness(void);
/* For the log: how loud the room is, and the least that counts as speech */
void phrase_levels(int *room, int *least);
/* The last complete phrase; NULL: none */
const struct recording *phrase_last(void);

#endif
