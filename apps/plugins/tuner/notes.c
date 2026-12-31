/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <stdlib.h>
#include "notes.h"

#define OCTAVE          (12 * SEMITONE)
#define FRACTION_BITS   30

/* ---- frequencies ---- */

/* The logarithm to base 2 of number / reference, times OCTAVE. Each squaring
 * of what is left gives one more binary digit. */
static int octaves_between(uint64_t number, uint64_t reference)
{
    uint64_t left = (number << FRACTION_BITS) / reference;
    const int64_t one = 1ll << FRACTION_BITS;
    int64_t result = 0;

    for (; left >= 2ull * one; left >>= 1)
        result += one;
    for (; left < (uint64_t)one; left <<= 1)
        result -= one;
    for (int64_t digit = one / 2; digit > one >> 20; digit >>= 1) {
        left = (left * left) >> FRACTION_BITS;
        if (left >= 2ull * one) {
            left >>= 1;
            result += digit;
        }
    }
    return (result * OCTAVE + one / 2) >> FRACTION_BITS;
}

int pitch_from_millihertz(int millihertz, int reference)
{
    return NOTE_A4 * SEMITONE +
           octaves_between(millihertz, (uint64_t)reference * 1000);
}

int millihertz_of_note(int note, int reference)
{
    /* 2^(n/12) for the notes from an A up, in 1/2^30ths */
    static const uint32_t steps[] = {
        1073741824, 1137589835, 1205234447, 1276901417, 1352829926,
        1433273380, 1518500250, 1608794974, 1704458901, 1805811301,
        1913190429, 2026954652,
    };
    int from_a = note - NOTE_A4 + 12 * 10;      /* above 0 for every note */
    uint64_t millihertz = ((uint64_t)reference * 1000 *
                           steps[from_a % 12]) >> (FRACTION_BITS - 10);
    int octave = from_a / 12 - 10;

    /* ten binary places were kept for the rounding */
    millihertz = octave >= 0 ? millihertz << octave : millihertz >> -octave;
    return (millihertz + 512) >> 10;
}

/* ---- names ---- */

struct note_name note_name(int note, bool flats)
{
    static const char sharp_letters[] = "CCDDEFFGGAAB";
    static const char flat_letters[] = "CDDEEFGGAABB";
    int step = note % 12;
    bool black = step == 1 || step == 3 || step == 6 || step == 8 ||
                 step == 10;

    return (struct note_name){
        .letter = flats ? flat_letters[step] : sharp_letters[step],
        .accidental = !black ? 0 : flats ? 'b' : '#',
        .octave = note / 12 - 1,
    };
}

void note_text(int note, bool flats, char *text, int size)
{
    struct note_name name = note_name(note, flats);
    char full[] = { name.letter, name.accidental, '\0', '\0' };
    int length = name.accidental ? 2 : 1;

    full[length] = name.octave < 0 ? '-' : '0' + name.octave;
    for (int i = 0; i < size; i++)
        text[i] = i <= length ? full[i] : '\0';
    text[size - 1] = '\0';
}

/* ---- instruments ---- */

const struct instrument instruments[] = {
    { { 0 } },
    { { 40, 45, 50, 55, 59, 64 } },
    { { 38, 45, 50, 55, 59, 64 } },
    { { 28, 33, 38, 43 } },
    { { 23, 28, 33, 38, 43 } },
    { { 67, 60, 64, 69 } },
    { { 55, 62, 69, 76 } },
    { { 48, 55, 62, 69 } },
    { { 36, 43, 50, 57 } },
    { { 67, 50, 55, 59, 62 } },
};
const int instrument_count = sizeof(instruments) / sizeof(instruments[0]);

int string_count(const struct instrument *instrument)
{
    int count = 0;

    while (count < MAX_STRINGS && instrument->strings[count])
        count++;
    return count;
}

int nearest_string(const struct instrument *instrument, int pitch)
{
    int nearest = 0, distance = 1000 * SEMITONE;

    for (int i = 0; i < string_count(instrument); i++) {
        int away = abs(pitch - instrument->strings[i] * SEMITONE);
        if (away < distance) {
            distance = away;
            nearest = i;
        }
    }
    return nearest;
}
