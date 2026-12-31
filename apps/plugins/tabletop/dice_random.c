/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "dice_random.h"

/* xoshiro128** by David Blackman and Sebastiano Vigna, in the public domain.
 * It must never be all zeros. */
static uint32_t state[4] = { 1, 2, 3, 4 };

static uint32_t rotate(uint32_t word, int bits)
{
    return word << bits | word >> (32 - bits);
}

uint32_t random_word(void)
{
    uint32_t result = rotate(state[1] * 5, 7) * 9;
    uint32_t shifted = state[1] << 9;

    state[2] ^= state[0];
    state[3] ^= state[1];
    state[1] ^= state[2];
    state[0] ^= state[3];
    state[2] ^= shifted;
    state[3] = rotate(state[3], 11);
    return result;
}

/* Every bit of the word changes about half of the result's (the end of
 * MurmurHash3, in the public domain) */
static uint32_t scramble(uint32_t word)
{
    word ^= word >> 16;
    word *= 0x85ebca6b;
    word ^= word >> 13;
    word *= 0xc2b2ae35;
    return word ^ word >> 16;
}

void random_stir(uint32_t something)
{
    enum { STEPS_TO_SPREAD = 16 };

    for (int i = 0; i < 4; i++) {
        something = scramble(something + 0x9e3779b9);
        state[i] ^= something;
    }
    if (!(state[0] | state[1] | state[2] | state[3]))
        state[0] = 1;
    for (int i = 0; i < STEPS_TO_SPREAD; i++)
        random_word();
}

bool random_share(uint32_t word, uint32_t count, uint32_t *number)
{
    uint32_t left_over = -count % count;    /* 2^32 % count */

    *number = word % count;
    return word >= left_over;
}

int random_between(int low, int high)
{
    uint32_t count = (uint32_t)high - low + 1, number;

    while (!random_share(random_word(), count, &number))
        ;
    return low + (int)number;
}
