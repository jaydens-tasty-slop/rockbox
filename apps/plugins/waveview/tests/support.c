/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "support.h"

static int read_memory(void *context, uint32_t offset, void *buffer, int size)
{
    struct memory_file *file = context;

    assert(size >= 0 && size <= BLOCK_BYTES);
    if (file->fails_after == 0)
        return -1;
    if (file->fails_after > 0)
        file->fails_after--;
    if (offset >= file->size)
        return 0;
    if ((uint32_t)size > file->size - offset)
        size = file->size - offset;
    memcpy(buffer, file->bytes + offset, size);
    return size;
}

struct wave_source memory_source(struct memory_file *file)
{
    return (struct wave_source){ read_memory, file, file->size };
}

void put_text(struct memory_file *file, const char *text)
{
    memcpy(file->bytes + file->size, text, strlen(text));
    file->size += strlen(text);
}

void put_number(struct memory_file *file, uint32_t value, int bytes)
{
    while (bytes-- > 0) {
        file->bytes[file->size++] = value;
        value >>= 8;
    }
}

void put_header(struct memory_file *file, int tag, int channels, int rate,
                int bits, uint32_t data)
{
    int frame = channels * ((bits + 7) / 8);

    put_text(file, "RIFF");
    put_number(file, data + 36, 4);
    put_text(file, "WAVEfmt ");
    put_number(file, 16, 4);
    put_number(file, tag, 2);
    put_number(file, channels, 2);
    put_number(file, rate, 4);
    put_number(file, (uint32_t)rate * frame, 4);
    put_number(file, frame, 2);
    put_number(file, bits, 2);
    put_text(file, "data");
    put_number(file, data, 4);
}

void read_everything(struct overview *overview, const struct wave *wave,
                     const struct wave_source *source)
{
    static uint8_t buffer[BLOCK_BYTES];
    struct changes changes;
    uint32_t steps = 0;

    while (overview_step(overview, wave, source, buffer, &changes)) {
        assert(changes.first >= 0 && changes.first <= changes.last);
        assert(changes.last < overview->count);
        assert(++steps < 10u * 1000 * 1000);
    }
    assert(overview_percent(overview, wave) == 100);
}

static void check_lane(const struct column *column, const struct wave *wave,
                       const uint8_t *frame, uint32_t count, int lanes,
                       int lane)
{
    int low = 32767, high = -32768, samples[2];
    double power = 0;

    for (uint32_t i = 0; i < count; i++) {
        wave_read_frame(wave, frame + i * wave->frame_bytes, lanes, samples);
        low = samples[lane] < low ? samples[lane] : low;
        high = samples[lane] > high ? samples[lane] : high;
        power += (double)samples[lane] * samples[lane] / count;
    }
    assert(column->low[lane] == low && column->high[lane] == high);
    /* the mean is rounded at every block */
    assert(abs((int)(power - column->power[lane])) <= (int)column->blocks + 1);
}

void check_columns(const struct overview *overview, const struct wave *wave,
                   const struct memory_file *file)
{
    for (int i = 0; i < overview->count; i++) {
        const struct column *column = &overview->columns[i];
        uint64_t start = ((uint64_t)overview->first + i) * overview->scale;
        if (start >= wave->frames) {
            assert(!column->frames);
            continue;
        }
        uint32_t count = wave->frames - start;
        count = count < overview->scale ? count : overview->scale;
        assert(column->frames == count);
        for (int lane = 0; lane < overview->lanes; lane++)
            check_lane(column, wave, file->bytes + wave->data_start +
                       start * wave->frame_bytes, count, overview->lanes,
                       lane);
    }
}
