/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "sequence.h"

#define FIXED_ONE  65536        /* 16.16 */

/* ---- how long a beat is ---- */

/* The tempo of an accelerated part, `quarters` (16.16) from its start; it
 * stays between the part's two tempos */
static int64_t accelerated_tempo(const struct part *part, int64_t quarters)
{
    int64_t from = (int64_t)part->tempo * FIXED_ONE;
    int64_t to = (int64_t)part->end_tempo * FIXED_ONE;
    int64_t tempo = from + part->acceleration * quarters / FIXED_ONE;
    int64_t low = from < to ? from : to, high = from < to ? to : from;

    return tempo < low ? low : tempo > high ? high : tempo;
}

/* Frames for a beat (1/65536ths) at a steady tempo (16.16) */
static int64_t beat_length(const struct part *part, int64_t tempo,
                           unsigned rate)
{
    uint64_t frames_a_minute = (uint64_t)rate * 60 * part->tempo_unit;

    return ((frames_a_minute << 32) / part->unit + tempo / 2) / tempo;
}

/* The tempo rises (or falls) within the beat too. Its length is the integral
 * of 1/tempo, here by Simpson's rule: exact to far below a frame for any
 * change that can be played. */
static int64_t accelerated_length(const struct part *part, int64_t start,
                                  int64_t quarters, unsigned rate)
{
    int64_t first = accelerated_tempo(part, start);
    int64_t middle = accelerated_tempo(part, start + quarters / 2);
    int64_t last = accelerated_tempo(part, start + quarters);

    return (beat_length(part, first, rate) +
            4 * beat_length(part, middle, rate) +
            beat_length(part, last, rate) + 3) / 6;
}

static int64_t beats_into_part(const struct sequence *sequence)
{
    const struct part *part = &sequence->parts[sequence->at.part];

    return (int64_t)sequence->at.bar * part->beats + sequence->at.beat;
}

static void time_beat(const struct sequence *sequence, unsigned rate,
                      struct beat *beat)
{
    const struct part *part = &sequence->parts[sequence->at.part];

    beat->tempo = part->tempo;
    if (sequence->tempo)
        beat->tempo = sequence->tempo;
    else if (part->beat_tempos)
        beat->tempo = part->beat_tempos[beats_into_part(sequence)];
    else if (part->acceleration) {
        int64_t quarters = (int64_t)4 * FIXED_ONE / part->unit;
        int64_t start = beats_into_part(sequence) * quarters;
        beat->tempo = (accelerated_tempo(part, start) + FIXED_ONE / 2) /
                      FIXED_ONE;
        beat->length = accelerated_length(part, start, quarters, rate);
        return;
    }
    beat->length = beat_length(part, (int64_t)beat->tempo * FIXED_ONE, rate);
}

struct beat sequence_beat(const struct sequence *sequence, unsigned rate)
{
    const struct part *part = &sequence->parts[sequence->at.part];
    struct beat beat = {
        .at = sequence->at,
        .strength = part->pattern[sequence->at.beat],
        .division = part->division,
        .gain = part->gain,
    };

    time_beat(sequence, rate, &beat);
    return beat;
}

/* ---- from beat to beat ---- */

static void practice_bar_done(struct sequence *sequence)
{
    struct practice *practice = &sequence->practice;

    if (!practice->active || ++practice->bars_done < practice->bars)
        return;
    practice->bars_done = 0;
    if (sequence->tempo + practice->step < practice->target)
        sequence->tempo += practice->step;
    else
        sequence->tempo = practice->target;
}

bool sequence_advance(struct sequence *sequence)
{
    const struct part *part = &sequence->parts[sequence->at.part];
    struct position *at = &sequence->at;

    if (++at->beat < part->beats)
        return true;
    at->beat = 0;
    practice_bar_done(sequence);
    if (++at->bar != part->bars || part->bars == 0)
        return true;
    at->bar = 0;
    if (++at->part < sequence->part_count)
        return true;
    at->part = 0;
    return sequence->repeat;
}

void sequence_seek(struct sequence *sequence, int direction)
{
    struct position *at = &sequence->at;
    uint32_t bars = sequence->parts[at->part].bars;

    at->beat = 0;
    if (direction > 0) {
        if (bars > 0 && at->bar + 1 < bars)
            at->bar++;
        else
            sequence_seek_part(sequence, 1);
    } else if (at->bar > 0)
        at->bar = bars > 0 ? at->bar - 1 : 0;
    else if (at->part > 0) {
        bars = sequence->parts[--at->part].bars;
        at->bar = bars > 0 ? bars - 1 : 0;
    }
}

void sequence_seek_part(struct sequence *sequence, int direction)
{
    struct position *at = &sequence->at;
    bool at_start = at->bar == 0 && at->beat == 0;

    if (direction > 0) {
        if (at->part + 1 == sequence->part_count)
            return;                     /* stay where it is */
        at->part++;
    } else if (at_start && at->part > 0)
        at->part--;
    at->bar = 0;
    at->beat = 0;
}

/* ---- between the beats ---- */

#define MAX_NOTES 4

static const struct { uint8_t count, offsets[MAX_NOTES]; } divisions[] = {
    [DIVISION_NONE]  = { 1, { 0 } },
    [DIVISION_TWO]   = { 2, { 0, 6 } },
    [DIVISION_THREE] = { 3, { 0, 4, 8 } },
    [DIVISION_FOUR]  = { 4, { 0, 3, 6, 9 } },
    [DIVISION_SWING] = { 2, { 0, 8 } },
};

int division_count(enum division division)
{
    return divisions[division].count;
}

int division_offset(enum division division, int index)
{
    return divisions[division].offsets[index];
}
