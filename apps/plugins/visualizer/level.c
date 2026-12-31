/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "level.h"
#include "options.h"
#include "fixedpoint.h"

#define PEAK_HOLD       (HZ * 5 / 4)

int log2_of(uint64_t number)
{
    if (number == 0)
        return 0;

    int whole = 63 - __builtin_clzll(number);
    int part = (whole >= 8 ? number >> (whole - 8) : number << (8 - whole)) &
               0xff;

    /* log2(1 + part) is part + 0.3465 part (1 - part), within 0.01 */
    return whole * 256 + part + part * (256 - part) * 89 / 65536;
}

int level_of_power(uint64_t power, int full_scale_bits)
{
    if (power == 0)
        return SILENCE;

    /* doubling the power adds 3.0103 dB */
    int level = (log2_of(power) - full_scale_bits * 256) * 7706 / 65536;

    return MAX(level, SILENCE);
}

static bool is_linear(void)
{
    return options.values[OPTION_SCALE] == SCALE_LINEAR;
}

/* The lowest level on a scale in decibels */
static int scale_floor(void)
{
    static const int16_t floors[] = { -480, -720, -960 };

    return floors[options.values[OPTION_RANGE]];
}

int level_decibel_position(int level)
{
    int floor = scale_floor();

    level = MIN(level, 0);
    return MAX(level - floor, 0) * FULL_POSITION / -floor;
}

int level_position(int level)
{
    if (level < 0 && is_linear())       /* 10 ^ (level / 200) */
        return (FULL_POSITION * (int64_t)fp16_exp(level * 7545 / 10)) >> 16;
    return level_decibel_position(level);
}

bool scale_mark(int index, int spacing, struct scale_mark *mark)
{
    if (is_linear()) {
        int percent = 100 - index * (spacing > 100 ? 50 : 25);
        mark->position = percent * FULL_POSITION / 100;
        rb->snprintf(mark->label, sizeof(mark->label), "%d", percent);
        return percent >= 0;
    }

    int level = -index * spacing;
    mark->position = level_position(level);
    rb->snprintf(mark->label, sizeof(mark->label), "%d", level / 10);
    return level >= scale_floor();
}

/* ---- */

/* Tenths of a decibel a second */
static int fall_speed(void)
{
    static const int16_t speeds[] = { 200, 400, 900 };

    return speeds[options.values[OPTION_SPEED]];
}

void falling_level_reset(struct falling_level *falling)
{
    *falling = (struct falling_level){ .level = SILENCE, .peak = SILENCE };
}

void falling_level_update(struct falling_level *falling, int level,
                          int elapsed)
{
    int fall = fall_speed() * elapsed / HZ;

    falling->level = MAX(level, MAX(falling->level - fall, SILENCE));
    if (falling->level >= falling->peak) {
        falling->peak = falling->level;
        falling->peak_held = 0;
    } else if (falling->peak_held < PEAK_HOLD)
        falling->peak_held += elapsed;
    else
        falling->peak = MAX(falling->peak - fall / 2, falling->level);
}
