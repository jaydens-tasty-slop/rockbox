/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "tuning.h"
#include "lib/ui/ui_numbers.h"

/* The nearest value allowed, and the tuning remembers that it was reached */
static int keep_within(struct tuning *tuning, int value, int low, int high)
{
    int limited = ui_clamp(value, low, high);

    if (limited != value)
        tuning->at_limit = true;
    return limited;
}

/* ---- what one is, given the others ---- */

int speed_from_stretch(int pitch, int stretch)
{
    return (pitch * stretch + NORMAL / 2) / NORMAL;
}

static int pitch_from_stretch(int speed, int stretch)
{
    return (speed * NORMAL + stretch / 2) / stretch;
}

int tuning_stretch(const struct tuning *tuning)
{
    int stretch;

    if (!tuning->apart)
        return NORMAL;
    stretch = (tuning->speed * NORMAL + tuning->pitch / 2) / tuning->pitch;
    /* the rounding may go past the end by one */
    return stretch < LEAST_STRETCH ? LEAST_STRETCH
         : stretch > MOST_STRETCH ? MOST_STRETCH : stretch;
}

/* ---- changing them ---- */

void tuning_set_speed(struct tuning *tuning, int speed)
{
    if (!tuning->apart) {
        tuning_set_pitch(tuning, speed);
        return;
    }
    tuning->at_limit = false;
    tuning->speed = keep_within(
        tuning, speed, speed_from_stretch(tuning->pitch, LEAST_STRETCH),
        speed_from_stretch(tuning->pitch, MOST_STRETCH));
}

void tuning_set_pitch(struct tuning *tuning, int pitch)
{
    tuning->at_limit = false;
    pitch = keep_within(tuning, pitch, LOWEST_PITCH, HIGHEST_PITCH);
    if (tuning->apart)
        pitch = keep_within(tuning, pitch,
                            pitch_from_stretch(tuning->speed, MOST_STRETCH),
                            pitch_from_stretch(tuning->speed, LEAST_STRETCH));
    else
        tuning->speed = pitch;
    tuning->pitch = pitch;
}

void tuning_set_apart(struct tuning *tuning, bool apart)
{
    tuning->apart = apart;
    tuning->at_limit = false;
    if (!apart)
        tuning->speed = tuning->pitch;
}

void tuning_reset(struct tuning *tuning)
{
    tuning->speed = tuning->pitch = NORMAL;
    tuning->at_limit = false;
}

bool tuning_is_normal(const struct tuning *tuning)
{
    return tuning->speed == NORMAL && tuning->pitch == NORMAL;
}

/* ---- semitones ---- */

#define CURVE_CENTS 20                  /* between two points of cent_curve */

/* 2^(n / 12) and 2^(n * CURVE_CENTS / 1200), in 1/65536 */
static const int semitone_factors[13] = {
    65536, 69433, 73562, 77936, 82570, 87480, 92682, 98193, 104032, 110218,
    116772, 123715, 131072,
};
static const int cent_curve[SEMITONE / CURVE_CENTS + 1] = {
    65536, 66298, 67068, 67847, 68635, 69433,
};

int pitch_from_cents(int cents)
{
    int above = cents + OCTAVE;         /* from an octave down */
    int octave = above / OCTAVE, semitone = above % OCTAVE / SEMITONE;
    int rest = above % SEMITONE, point = rest / CURVE_CENTS;
    int curve = cent_curve[point] +
                (cent_curve[point + 1] - cent_curve[point]) *
                (rest % CURVE_CENTS) / CURVE_CENTS;
    long long factor = (long long)semitone_factors[semitone] * curve;

    /* both factors' 16 bits; half the pitch at the start of the range */
    return ((factor * (LOWEST_PITCH << octave) >> 31) + 1) >> 1;
}

int cents_from_pitch(int pitch)
{
    int low = -OCTAVE, high = OCTAVE;

    while (high - low > 1) {
        int middle = low + (high - low) / 2;
        if (pitch_from_cents(middle) <= pitch)
            low = middle;
        else
            high = middle;
    }
    return pitch - pitch_from_cents(low) < pitch_from_cents(high) - pitch
         ? low : high;
}

int whole_step(int value, int step, int direction)
{
    int past = value % step;            /* the last whole step */

    if (past < 0)
        past += step;
    if (past == 0)
        return value + direction * step;
    return value - past + (direction > 0 ? step : 0);
}
