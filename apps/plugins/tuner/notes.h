/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Notes, their pitches, and the strings of instruments. Plain C.
 *
 * A pitch is counted in tenths of a cent, from 0 at the C below a piano's
 * lowest note: a semitone is SEMITONE, and note 69 is the A of 440 Hz (the
 * numbers MIDI uses). */
#ifndef TUNER_NOTES_H
#define TUNER_NOTES_H

#include <stdbool.h>
#include <stdint.h>

#define SEMITONE        1000            /* 100 cents, in tenths */
#define NOTE_A4         69
#define NO_NOTE         (-1)

/* `reference` is the A's frequency in Hz */
int pitch_from_millihertz(int millihertz, int reference);
int millihertz_of_note(int note, int reference);

struct note_name {
    char letter;                /* 'A'..'G' */
    char accidental;            /* '#', 'b' or 0 */
    int octave;
};
struct note_name note_name(int note, bool flats);
/* "F#3" */
void note_text(int note, bool flats, char *text, int size);

/* ---- instruments ---- */

#define MAX_STRINGS 6

/* The screens have their names, in the same order */
struct instrument {
    uint8_t strings[MAX_STRINGS];   /* notes, as one holds it; 0: no more */
};
extern const struct instrument instruments[];
extern const int instrument_count;  /* the first has no strings: any note */

int string_count(const struct instrument *instrument);
/* The string a pitch is nearest to */
int nearest_string(const struct instrument *instrument, int pitch);

#endif
