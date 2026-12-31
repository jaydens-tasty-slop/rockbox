/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <stdlib.h>
#include "sim_microphone.h"

#define SAMPLES_A_TICK  (44100 / HZ)

static int file = -1;
static long next_tick;
static int16_t heard[SAMPLES_A_TICK];
static int position;

void sim_microphone_open(void)
{
    const char *path = getenv("ROCKIE_MICROPHONE");

    file = path ? rb->open(path, O_RDONLY) : -1;
    next_tick = *rb->current_tick;
    position = SAMPLES_A_TICK;
}

void sim_microphone_close(void)
{
    if (file >= 0)
        rb->close(file);
    file = -1;
}

static void hear_a_tick(void)
{
    int size = file >= 0 ? rb->read(file, heard, sizeof(heard)) : 0;

    size = MAX(size, 0);
    rb->memset((char *)heard + size, 0, sizeof(heard) - size);
    position = 0;
    next_tick++;
}

bool sim_microphone_next(int16_t *sample)
{
    if (position == SAMPLES_A_TICK)
    {
        if (!TIME_BEFORE(next_tick, *rb->current_tick))
            return false;
        hear_a_tick();
    }
    *sample = heard[position++];
    return true;
}
