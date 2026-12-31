/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What is kept on the card. */
#ifndef TUNER_SAVED_H
#define TUNER_SAVED_H

#include "plugin.h"

#define LOWEST_REFERENCE    415         /* baroque pitch */
#define HIGHEST_REFERENCE   466
#define LOWEST_TONE         24
#define HIGHEST_TONE        96
#define MAX_SENSITIVITY     10

struct saved {
    uint32_t version;
    uint16_t reference;         /* the A in Hz */
    uint8_t instrument;
    uint8_t tone_note;          /* what the tone plays without an instrument */
    uint8_t transpose;          /* a written C sounds so many semitones up */
    uint8_t sensitivity;        /* 1..MAX_SENSITIVITY */
    bool flats;                 /* Bb rather than A# */
    int gain;                   /* the microphone's */
};
extern struct saved saved;

void saved_load(void);
void saved_store(void);

#endif
