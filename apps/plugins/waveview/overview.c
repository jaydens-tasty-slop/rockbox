/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <string.h>
#include "overview.h"
#include "lib/ui/ui_numbers.h"

#define NOTHING_LEFT UINT32_MAX

/* ---- where columns are in the file ---- */

uint32_t overview_fit(const struct wave *wave, int count)
{
    return (wave->frames - 1) / count + 1;
}

uint32_t overview_total(const struct wave *wave, uint32_t scale)
{
    return (wave->frames - 1) / scale + 1;
}

static uint64_t column_start(const struct overview *overview, int index)
{
    return ((uint64_t)overview->first + index) * overview->scale;
}

static uint32_t column_frames(const struct overview *overview,
                              const struct wave *wave, int index)
{
    uint64_t start = column_start(overview, index);

    if (start >= wave->frames)
        return 0;
    uint32_t left = wave->frames - start;
    return left < overview->scale ? left : overview->scale;
}

static uint32_t frames_in_block(const struct wave *wave)
{
    return BLOCK_BYTES / wave->frame_bytes;
}

static uint32_t blocks_in_column(const struct overview *overview,
                                 const struct wave *wave, int index)
{
    uint32_t frames = column_frames(overview, wave, index);

    return frames ? (frames - 1) / frames_in_block(wave) + 1 : 0;
}

static uint32_t blocks_wanted(const struct overview *overview,
                              const struct wave *wave, int index)
{
    uint32_t blocks = blocks_in_column(overview, wave, index);

    return blocks < overview->most_blocks ? blocks : overview->most_blocks;
}

/* ---- a column ---- */

static void add_frame(struct column *column, const int samples[2], int lanes)
{
    for (int lane = 0; lane < lanes; lane++) {
        if (samples[lane] < column->low[lane])
            column->low[lane] = samples[lane];
        if (samples[lane] > column->high[lane])
            column->high[lane] = samples[lane];
    }
}

/* The mean of `count` more squares joins that of the column */
static uint32_t join_power(const struct column *column, int lane,
                           uint64_t squares, uint32_t count)
{
    int64_t mean = squares / count, before = column->power[lane];

    return before + (mean - before) * count /
                    ((int64_t)column->frames + count);
}

static void add_frames(struct column *column, const struct wave *wave,
                       int lanes, const uint8_t *bytes, uint32_t count)
{
    uint64_t squares[2] = { 0, 0 };
    int samples[2];

    if (!count)
        return;
    if (!column->frames) {
        wave_read_frame(wave, bytes, lanes, samples);
        for (int lane = 0; lane < 2; lane++) {
            column->low[lane] = column->high[lane] = samples[lane];
            column->power[lane] = 0;
        }
    }
    for (uint32_t i = 0; i < count; i++) {
        wave_read_frame(wave, bytes + i * wave->frame_bytes, lanes, samples);
        add_frame(column, samples, lanes);
        squares[0] += samples[0] * samples[0];
        squares[1] += samples[1] * samples[1];
    }
    for (int lane = 0; lane < 2; lane++)
        column->power[lane] = join_power(column, lane, squares[lane], count);
    column->frames += count;
}

int column_average(const struct column *column, int lane)
{
    return ui_square_root(column->power[lane]);
}

int column_peak(const struct column *column, int lanes)
{
    int peak = 0;

    for (int lane = 0; lane < lanes; lane++) {
        if (column->high[lane] > peak)
            peak = column->high[lane];
        if (-column->low[lane] > peak)
            peak = -column->low[lane];
    }
    return peak;
}

/* ---- another stretch ---- */

static const struct column *column_at(const struct overview *overview,
                                      uint64_t frame)
{
    uint64_t column = frame / overview->scale;

    if (column < overview->first ||
        column >= (uint64_t)overview->first + overview->count)
        return NULL;
    return &overview->columns[column - overview->first];
}

static struct column guess(const struct column *from, int from_lanes)
{
    struct column column = *from;

    if (from_lanes == 1) {
        column.low[1] = column.low[0];
        column.high[1] = column.high[0];
        column.power[1] = column.power[0];
    }
    column.frames = column.blocks = 0;
    return column;
}

static bool is_same_scale(const struct overview *a, const struct overview *b)
{
    return a->scale == b->scale && a->lanes == b->lanes;
}

void overview_carry_over(struct overview *next, const struct overview *before,
                         const struct overview *whole)
{
    for (int i = 0; i < next->count; i++) {
        uint64_t start = column_start(next, i);
        const struct column *known = before ? column_at(before, start) : NULL;
        const struct column *rough = whole ? column_at(whole, start) : NULL;

        if (known && is_same_scale(next, before))
            next->columns[i] = *known;
        else if (known)
            next->columns[i] = guess(known, before->lanes);
        else if (rough)
            next->columns[i] = guess(rough, whole->lanes);
        else
            memset(&next->columns[i], 0, sizeof(next->columns[i]));
    }
}

/* ---- reading ---- */

static uint32_t common_divisor(uint32_t a, uint32_t b)
{
    while (b) {
        uint32_t rest = a % b;
        a = b;
        b = rest;
    }
    return a;
}

/* The blocks of a column in an order that is spread out from the first few
 * on: steps of the golden ratio, which come to every block once */
static uint32_t spread_block(uint32_t turn, uint32_t blocks)
{
    uint32_t step = (uint64_t)blocks * 618 / 1000;

    while (step > 1 && common_divisor(step, blocks) != 1)
        step--;
    return blocks > 1 ? (uint64_t)turn * (step ? step : 1) % blocks : 0;
}

/* The first of the columns that have been read least; -1: all are done */
static int neediest(const struct overview *overview, const struct wave *wave)
{
    uint32_t least = NOTHING_LEFT;
    int index = -1;

    for (int i = 0; i < overview->count; i++) {
        uint32_t blocks = overview->columns[i].blocks;
        if (blocks < least && blocks < blocks_wanted(overview, wave, i)) {
            least = blocks;
            index = i;
        }
    }
    return index;
}

static uint32_t read_frames(const struct wave *wave,
                            const struct wave_source *source, uint8_t *buffer,
                            uint64_t start, uint32_t count)
{
    int got = source->read_at(source->context,
                              wave->data_start + start * wave->frame_bytes,
                              buffer, count * wave->frame_bytes);

    return got > 0 ? got / wave->frame_bytes : 0;
}

/* Columns of many blocks: one of them */
static void read_part(struct overview *overview, const struct wave *wave,
                      const struct wave_source *source, uint8_t *buffer,
                      int index)
{
    struct column *column = &overview->columns[index];
    uint32_t frames = column_frames(overview, wave, index);
    uint32_t block = spread_block(column->blocks,
                                  blocks_in_column(overview, wave, index));
    uint32_t offset = block * frames_in_block(wave);
    uint32_t count = frames - offset < frames_in_block(wave)
                         ? frames - offset : frames_in_block(wave);

    count = read_frames(wave, source, buffer,
                        column_start(overview, index) + offset, count);
    add_frames(column, wave, overview->lanes, buffer, count);
    column->blocks++;
}

/* Columns so small that a block has several: returns the last one */
static int read_run(struct overview *overview, const struct wave *wave,
                    const struct wave_source *source, uint8_t *buffer,
                    int index)
{
    uint32_t wanted = 0, used = 0, more;
    int end = index;

    while (end < overview->count && !overview->columns[end].blocks) {
        more = column_frames(overview, wave, end);
        if (!more || wanted + more > frames_in_block(wave))
            break;
        wanted += more;
        end++;
    }
    uint32_t got = read_frames(wave, source, buffer,
                               column_start(overview, index), wanted);
    for (int i = index; i < end; i++) {
        uint32_t count = column_frames(overview, wave, i);
        if (count > got - used)
            count = got - used;
        add_frames(&overview->columns[i], wave, overview->lanes,
                   buffer + used * wave->frame_bytes, count);
        overview->columns[i].blocks++;
        used += count;
    }
    return end - 1;
}

bool overview_step(struct overview *overview, const struct wave *wave,
                   const struct wave_source *source, uint8_t *buffer,
                   struct changes *changes)
{
    int index = neediest(overview, wave);

    if (index < 0)
        return false;
    changes->first = changes->last = index;
    if (overview->scale > frames_in_block(wave))
        read_part(overview, wave, source, buffer, index);
    else
        changes->last = read_run(overview, wave, source, buffer, index);
    return true;
}

/* ---- how far it is ---- */

uint32_t overview_known(const struct overview *overview,
                        const struct wave *wave)
{
    int index = neediest(overview, wave);

    return index < 0 ? NOTHING_LEFT : overview->columns[index].blocks;
}

int overview_percent(const struct overview *overview, const struct wave *wave)
{
    uint64_t done = 0, wanted = 0;

    for (int i = 0; i < overview->count; i++) {
        uint32_t blocks = blocks_wanted(overview, wave, i);
        uint32_t tried = overview->columns[i].blocks;
        done += tried < blocks ? tried : blocks;
        wanted += blocks;
    }
    return wanted ? done * 100 / wanted : 100;
}

bool overview_is_exact(const struct overview *overview,
                       const struct wave *wave)
{
    for (int i = 0; i < overview->count; i++)
        if (overview->columns[i].frames < column_frames(overview, wave, i))
            return false;
    return true;
}
