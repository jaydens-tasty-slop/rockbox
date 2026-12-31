/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What is set by hand: a tempo, a meter with its accents, and what is heard
 * between the beats. */
#ifndef BEAT_RHYTHM_H
#define BEAT_RHYTHM_H

#include "plugin.h"
#include "sequence.h"

#define LOWEST_TEMPO    10
#define HIGHEST_TEMPO   400
#define MAX_HAND_BEATS  16      /* in a bar; track files may have more */

struct rhythm {
    uint16_t tempo;             /* beats a minute, whatever note a beat is */
    uint8_t beats, unit;        /* 3 and 4 in 3/4 */
    uint8_t division;           /* enum division */
    char pattern[MAX_HAND_BEATS]; /* BEAT_ACCENT... */
};

/* 4/4 at 120 */
void rhythm_set_defaults(struct rhythm *rhythm);
/* With the usual accents: the first beat, and in 6/8, 9/8 and 12/8 every
 * third */
void rhythm_set_meter(struct rhythm *rhythm, int beats, int unit);
/* Accent, normal, silent and round again */
void rhythm_next_strength(struct rhythm *rhythm, int beat);
/* For what comes from a file */
bool rhythm_is_valid(const struct rhythm *rhythm);

int clamp_tempo(int tempo);
/* "Andante"... */
const char *tempo_name(int tempo);

#endif
