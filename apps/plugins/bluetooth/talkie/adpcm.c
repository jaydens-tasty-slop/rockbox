/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "adpcm.h"

#define LAST_STEP 88

static const int16_t steps[LAST_STEP + 1] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41,
    45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190,
    209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
    876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499,
    2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845,
    8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385,
    24623, 27086, 29794, 32767
};

static int clamp(int value, int low, int high)
{
    return value < low ? low : value > high ? high : value;
}

/* What a code says, on both sides: that keeps them the same */
static int apply_code(struct adpcm_state *state, int code)
{
    static const int8_t index_change[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };
    int step = steps[state->step_index];
    int change = step >> 3;

    if (code & 4)
        change += step;
    if (code & 2)
        change += step >> 1;
    if (code & 1)
        change += step >> 2;
    state->predicted = clamp(state->predicted + (code & 8 ? -change : change),
                             -32768, 32767);
    state->step_index = clamp(state->step_index + index_change[code & 7],
                              0, LAST_STEP);
    return state->predicted;
}

static int encode_sample(struct adpcm_state *state, int sample)
{
    int step = steps[state->step_index];
    int difference = sample - state->predicted;
    int code = 0;

    if (difference < 0)
    {
        code = 8;
        difference = -difference;
    }
    for (int bit = 4; bit > 0; bit >>= 1)
    {
        if (difference >= step)
        {
            code |= bit;
            difference -= step;
        }
        step >>= 1;
    }
    apply_code(state, code);
    return code;
}

void adpcm_encode(struct adpcm_state *state, const int16_t *samples, int count,
                  uint8_t *codes)
{
    for (int i = 0; i < count; i += 2)
    {
        int first = encode_sample(state, samples[i]);
        codes[i / 2] = first | encode_sample(state, samples[i + 1]) << 4;
    }
}

void adpcm_decode(struct adpcm_state *state, const uint8_t *codes, int count,
                  int16_t *samples)
{
    if (state->step_index > LAST_STEP)      /* it came from outside */
        state->step_index = LAST_STEP;
    for (int i = 0; i < count; i += 2)
    {
        samples[i] = apply_code(state, codes[i / 2] & 15);
        samples[i + 1] = apply_code(state, codes[i / 2] >> 4);
    }
}
