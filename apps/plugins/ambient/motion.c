/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "motion.h"
#include "fixedpoint.h"

#define QUARTER_TURN (FULL_TURN / 4)

static int16_t quarter_sine[QUARTER_TURN + 1];
static uint8_t heights[256];            /* the noise's, at the cells' corners */

void motion_init(void)
{
    const unsigned long phase_step = 0x100000000ull / FULL_TURN;

    for (int i = 0; i <= QUARTER_TURN; i++)
        quarter_sine[i] = fp_sincos(i * phase_step, NULL) >> 21;
    rb->srand(*rb->current_tick);
    for (int i = 0; i < 256; i++)
        heights[i] = rb->rand();
}

int sine(int angle)
{
    int in_quarter = angle & (QUARTER_TURN - 1);
    int quarter = (angle / QUARTER_TURN) & 3;

    if (angle < 0)
        return -sine(-angle);
    if (quarter & 1)
        in_quarter = QUARTER_TURN - in_quarter;
    return quarter & 2 ? -quarter_sine[in_quarter] : quarter_sine[in_quarter];
}

/* ---- noise ---- */

/* The way from one corner to the next starts and ends level */
static inline int eased(int part)
{
    return (part * part * (3 * NOISE_CELL - 2 * part)) >> 16;
}

static inline int height_at(int column, int row)
{
    return heights[(column + 57 * row + (row >> 3) * 131) & 0xff];
}

int noise(int x, int y)
{
    int column = x >> 8, row = y >> 8;
    int across = eased(x & 0xff), down = eased(y & 0xff);
    int top = height_at(column, row) * (256 - across) +
              height_at(column + 1, row) * across;
    int bottom = height_at(column, row + 1) * (256 - across) +
                 height_at(column + 1, row + 1) * across;

    return (top * (256 - down) + bottom * down) >> 16;
}

/* ---- chance ---- */

int random_below(int limit)
{
    return rb->rand() % MAX(limit, 1);
}

int random_between(int low, int high)
{
    return low + random_below(high - low + 1);
}

bool happens_every(int ticks, int elapsed)
{
    return random_below(ticks) < elapsed;
}
