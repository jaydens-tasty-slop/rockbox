/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "rhythm.h"
#include "lib/ui/ui_numbers.h"

void rhythm_set_defaults(struct rhythm *rhythm)
{
    rhythm->tempo = 120;
    rhythm->division = DIVISION_NONE;
    rhythm_set_meter(rhythm, 4, 4);
}

void rhythm_set_meter(struct rhythm *rhythm, int beats, int unit)
{
    bool in_threes = unit >= 8 && beats > 3 && beats % 3 == 0;

    rhythm->beats = beats;
    rhythm->unit = unit;
    for (int beat = 0; beat < MAX_HAND_BEATS; beat++) {
        bool accent = beat == 0 || (in_threes && beat % 3 == 0);
        rhythm->pattern[beat] = accent ? BEAT_ACCENT : BEAT_NORMAL;
    }
}

void rhythm_next_strength(struct rhythm *rhythm, int beat)
{
    char *strength = &rhythm->pattern[beat];

    *strength = *strength == BEAT_ACCENT ? BEAT_NORMAL
              : *strength == BEAT_NORMAL ? BEAT_SILENT : BEAT_ACCENT;
}

static bool is_strength(char strength)
{
    return strength == BEAT_ACCENT || strength == BEAT_NORMAL ||
           strength == BEAT_SILENT;
}

bool rhythm_is_valid(const struct rhythm *rhythm)
{
    int unit = rhythm->unit;

    for (int beat = 0; beat < MAX_HAND_BEATS; beat++)
        if (!is_strength(rhythm->pattern[beat]))
            return false;
    return rhythm->tempo == clamp_tempo(rhythm->tempo) &&
           rhythm->beats >= 1 && rhythm->beats <= MAX_HAND_BEATS &&
           (unit == 2 || unit == 4 || unit == 8 || unit == 16) &&
           rhythm->division < DIVISION_COUNT;
}

int clamp_tempo(int tempo)
{
    return ui_clamp(tempo, LOWEST_TEMPO, HIGHEST_TEMPO);
}

const char *tempo_name(int tempo)
{
    static const struct { int below; const char *name; } names[] = {
        { 40, "Grave" }, { 60, "Largo" }, { 66, "Larghetto" },
        { 76, "Adagio" }, { 108, "Andante" }, { 120, "Moderato" },
        { 156, "Allegro" }, { 176, "Vivace" }, { 200, "Presto" },
    };

    for (unsigned i = 0; i < ARRAYLEN(names); i++)
        if (tempo < names[i].below)
            return names[i].name;
    return "Prestissimo";
}
