/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Tracks of parts with their own tempos, from .tempo files in the format of
 * klick (http://das.nasophon.de/klick/). One part a line:
 *
 *     [label:] bars [meter] tempo [pattern] [volume]     # comment
 *
 * with the tempo as 120, 90-150 (over the part), 90-150*0.25 (that much more
 * each bar), 90-150/4 (one more every 4 bars) or 120,118,... (each beat). */
#ifndef BEAT_TEMPO_FILE_H
#define BEAT_TEMPO_FILE_H

#include "sequence.h"

#define MAX_PARTS        128
#define TRACK_TEXT       2048   /* labels and patterns */
#define TRACK_TEMPOS     1024   /* beats with a tempo of their own */

enum tempo_error {
    TEMPO_OK, TEMPO_MISSING, TEMPO_BAD_TEMPO, TEMPO_BAD_METER,
    TEMPO_BAD_PATTERN, TEMPO_BAD_VOLUME, TEMPO_TOO_LONG,
};

struct track {
    struct part parts[MAX_PARTS];
    int part_count;
    /* the first line that was not understood, and how many there were */
    enum tempo_error first_error;
    int first_error_line, error_count;
    /* the parts' own */
    char text[TRACK_TEXT];
    int text_used;
    uint16_t tempos[TRACK_TEMPOS];
    int tempos_used;
};

void track_clear(struct track *track);
/* Read a line (changed on the way) and add its part, if it holds one */
void track_add_line(struct track *track, char *line, int line_number);

/* "Xxxx...": a stressed first beat, for up to MAX_BEATS */
extern const char default_pattern[MAX_BEATS + 1];

#endif
