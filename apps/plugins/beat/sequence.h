/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Which beat comes after which, how strong it is and how long it lasts. Plain
 * C without Rockbox, so it can be tested on a PC. */
#ifndef BEAT_SEQUENCE_H
#define BEAT_SEQUENCE_H

#include <stdbool.h>
#include <stdint.h>

#define MAX_BEATS    64         /* in a bar */
#define MIN_TEMPO    1
#define MAX_TEMPO    2000       /* in a track; by hand it is less */
#define FULL_GAIN    256

/* How a beat sounds, as the letters of a .tempo file's pattern */
#define BEAT_ACCENT  'X'
#define BEAT_NORMAL  'x'
#define BEAT_SILENT  '.'

/* What is heard between two beats */
enum division {
    DIVISION_NONE, DIVISION_TWO, DIVISION_THREE, DIVISION_FOUR,
    DIVISION_SWING, DIVISION_COUNT
};

/* A stretch of music with one meter and one way of keeping time */
struct part {
    const char *label;          /* "": none */
    uint32_t bars;              /* 0: it never ends */
    uint8_t beats, unit;        /* 3 and 4 in 3/4 */
    uint8_t tempo_unit;         /* the note the tempo counts: 4, a quarter */
    uint8_t division;
    uint16_t tempo, end_tempo;  /* notes a minute */
    int32_t acceleration;       /* tempo gained in a quarter note, 16.16 */
    const uint16_t *beat_tempos;/* one for each beat of the part, or NULL */
    uint16_t gain;              /* loudness: FULL_GAIN is as set */
    const char *pattern;        /* a letter for each beat of the bar */
};

/* Practice: the tempo goes up by `step` every `bars` bars */
struct practice {
    bool active;
    uint16_t target;
    uint8_t step, bars;
    uint8_t bars_done;
};

struct position { int part; uint32_t bar; int beat; };

struct sequence {
    const struct part *parts;
    int part_count;
    bool repeat;                /* from the start after the last part */
    uint16_t tempo;             /* instead of the parts'; 0: theirs */
    struct practice practice;
    struct position at;         /* the next beat to play */
};

/* One beat, described */
struct beat {
    struct position at;
    char strength;              /* BEAT_ACCENT... */
    uint8_t division;
    uint16_t tempo;             /* rounded */
    uint16_t gain;
    int64_t length;             /* frames of audio, 1/65536ths */
};

/* The beat at sequence->at, for a sound output of `rate` frames a second */
struct beat sequence_beat(const struct sequence *sequence, unsigned rate);

/* On to the next beat; false: that was the last one, and `at` is at the
 * start again */
bool sequence_advance(struct sequence *sequence);

/* A bar back or on, over the ends of parts. A part without an end is one
 * step: there is no last bar to go to. */
void sequence_seek(struct sequence *sequence, int direction);
void sequence_seek_part(struct sequence *sequence, int direction);

int division_count(enum division division);
/* Where note `index` of a division falls: 1/12ths of the beat */
int division_offset(enum division division, int index);

#endif
