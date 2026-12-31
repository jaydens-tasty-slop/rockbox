/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A stretch of the recording in columns, one for each pixel across. It is
 * there at once from a few samples of the file, and gets better with every
 * step. No drawing in here. */
#ifndef WAVEVIEW_OVERVIEW_H
#define WAVEVIEW_OVERVIEW_H

#include "wave.h"

#ifndef OVERVIEW_COLUMNS
#include "config.h"
#define OVERVIEW_COLUMNS (LCD_WIDTH - 8)        /* less the margins */
#endif

/* The bytes read in one go */
#define BLOCK_BYTES 3072

struct column {
    int16_t low[2], high[2];            /* of each lane */
    uint32_t power[2];                  /* mean of the squares */
    uint32_t frames;                    /* read; 0: a guess, or nothing yet */
    uint32_t blocks;                    /* tried */
};

struct overview {
    uint32_t first;                     /* column 0 is this one of the file */
    uint32_t scale;                     /* frames in a column */
    int count, lanes;
    uint32_t most_blocks;               /* a column is good enough with these */
    struct column columns[OVERVIEW_COLUMNS];
};

/* Which columns a step changed: first..last */
struct changes { int first, last; };

/* How many frames a column needs for `count` of them to show it all */
uint32_t overview_fit(const struct wave *wave, int count);
/* Columns of the whole file at that scale */
uint32_t overview_total(const struct wave *wave, uint32_t scale);

/* Show another stretch, or the same closer or with other lanes: `next`, with
 * its first, scale, count, lanes and most_blocks set. Columns that `before`
 * has are kept, and others start as a guess from it or from `whole`. Either
 * may be NULL. */
void overview_carry_over(struct overview *next, const struct overview *before,
                         const struct overview *whole);

/* Read one block into the column that needs it most. false: all is as good
 * as it gets. `buffer` has BLOCK_BYTES. */
bool overview_step(struct overview *overview, const struct wave *wave,
                   const struct wave_source *source, uint8_t *buffer,
                   struct changes *changes);
/* Blocks tried in the least known column */
uint32_t overview_known(const struct overview *overview,
                        const struct wave *wave);
/* 0..100, how far reading is */
int overview_percent(const struct overview *overview, const struct wave *wave);
/* true: every sample of these columns has been read */
bool overview_is_exact(const struct overview *overview,
                       const struct wave *wave);

/* The square root of the power: the level that is heard, 0..32767 */
int column_average(const struct column *column, int lane);
/* The level furthest from silence, 0..32768 */
int column_peak(const struct column *column, int lanes);

#endif
