/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <string.h>
#include "wave.h"

#define MOST_CHUNKS   1000              /* a header longer than this is none */
#define FORMAT_BYTES  40                /* of the format chunk, all we need */
#define LOWEST_RATE   1000              /* so that any time in 4 GB fits 32 bits */
#define SIZE_UNKNOWN  0xffffffffu       /* a recorder didn't come back to it */

enum { FORMAT_PCM = 1, FORMAT_FLOAT = 3, FORMAT_EXTENSIBLE = 0xfffe };

/* What the chunks before the samples say */
struct header {
    uint8_t format[FORMAT_BYTES];
    int format_size;                    /* 0: not seen yet */
    uint32_t data_start, data_size;     /* data_start 0: not seen yet */
    uint64_t long_size;                 /* RF64: of files over 4 GB */
};

static uint32_t little16(const uint8_t *bytes)
{
    return bytes[0] | bytes[1] << 8;
}

static uint32_t little32(const uint8_t *bytes)
{
    return little16(bytes) | little16(bytes + 2) << 16;
}

static int read_at(const struct wave_source *source, uint32_t offset,
                   void *buffer, int size)
{
    int got = source->read_at(source->context, offset, buffer, size);

    return got < 0 ? 0 : got;
}

/* ---- chunks ---- */

static void read_long_size(struct header *header,
                           const struct wave_source *source, uint32_t offset)
{
    uint8_t sizes[16];                  /* of the file, then of the samples */

    if (read_at(source, offset, sizes, sizeof(sizes)) == sizeof(sizes))
        header->long_size = little32(sizes + 8) |
                            (uint64_t)little32(sizes + 12) << 32;
}

static void read_chunk(struct header *header, const struct wave_source *source,
                       const uint8_t *start, uint32_t offset)
{
    uint32_t size = little32(start + 4);

    if (!memcmp(start, "fmt ", 4) && !header->format_size) {
        int wanted = size < FORMAT_BYTES ? size : FORMAT_BYTES;
        header->format_size = read_at(source, offset, header->format, wanted);
    } else if (!memcmp(start, "ds64", 4))
        read_long_size(header, source, offset);
    else if (!memcmp(start, "data", 4) && !header->data_start) {
        header->data_start = offset;
        header->data_size = size;
    }
}

static void read_chunks(struct header *header, const struct wave_source *source)
{
    uint64_t offset = 12;
    uint8_t start[8];

    for (int i = 0; i < MOST_CHUNKS && offset + 8 <= source->size; i++) {
        if (header->data_start && header->format_size)
            return;
        if (read_at(source, offset, start, sizeof(start)) != sizeof(start))
            return;
        offset += sizeof(start);
        read_chunk(header, source, start, offset);
        offset += (uint64_t)little32(start + 4) + (start[4] & 1);
    }
}

/* ---- what they mean ---- */

static bool is_plain(const struct wave *wave, uint32_t tag)
{
    if (tag != FORMAT_PCM && tag != FORMAT_FLOAT)
        return false;
    if (wave->is_float && wave->bits != 32)
        return false;
    return wave->bits >= 8 && wave->bits <= 32 && wave->channels > 0 &&
           wave->rate >= LOWEST_RATE && wave->frame_bytes <= WAVE_MOST_FRAME_BYTES;
}

static bool read_format(struct wave *wave, const struct header *header)
{
    const uint8_t *format = header->format;
    uint32_t tag = little16(format);

    if (header->format_size < 16)
        return false;
    if (tag == FORMAT_EXTENSIBLE)
        tag = header->format_size >= 26 ? little16(format + 24) : FORMAT_PCM;
    wave->is_float = tag == FORMAT_FLOAT;
    wave->channels = little16(format + 2);
    wave->rate = little32(format + 4);
    wave->bits = little16(format + 14);
    /* the frame's size is given too, but not always right */
    wave->sample_bytes = (wave->bits + 7) / 8;
    wave->frame_bytes = wave->sample_bytes * wave->channels;
    return is_plain(wave, tag);
}

/* Bytes of samples: what the header says, if the file has them */
static uint32_t data_bytes(const struct header *header, uint32_t file_size)
{
    uint32_t there = file_size - header->data_start;
    uint64_t said = header->data_size;

    if (said == SIZE_UNKNOWN && header->long_size)
        said = header->long_size;
    return said == 0 || said > there ? there : said;
}

enum wave_status wave_open(struct wave *wave, const struct wave_source *source)
{
    struct header header;
    uint8_t start[12];

    memset(wave, 0, sizeof(*wave));
    memset(&header, 0, sizeof(header));
    if (read_at(source, 0, start, sizeof(start)) != sizeof(start) ||
        (memcmp(start, "RIFF", 4) && memcmp(start, "RF64", 4)) ||
        memcmp(start + 8, "WAVE", 4))
        return WAVE_IS_OTHER;
    read_chunks(&header, source);
    if (!header.format_size)
        return WAVE_IS_OTHER;
    if (!read_format(wave, &header))
        return WAVE_IS_PACKED;
    if (!header.data_start)
        return WAVE_IS_EMPTY;
    wave->data_start = header.data_start;
    wave->frames = data_bytes(&header, source->size) / wave->frame_bytes;
    return wave->frames ? WAVE_OK : WAVE_IS_EMPTY;
}

/* ---- samples ---- */

/* 1.0 is full level; without a floating point unit, by its bits */
static int sample_from_float(uint32_t bits)
{
    int exponent = bits >> 23 & 0xff;
    int shift = 135 - exponent;         /* to 1.0 = 32768 */
    int level;

    if (exponent >= 127)
        level = 32767;
    else
        level = shift > 24 ? 0 : (int)((bits & 0x7fffff) | 0x800000) >> shift;
    return bits >> 31 ? -level : level;
}

static int read_sample(const struct wave *wave, const uint8_t *bytes)
{
    if (wave->sample_bytes == 1)
        return (bytes[0] - 128) * 256;
    if (wave->is_float)
        return sample_from_float(little32(bytes));
    return (int16_t)little16(bytes + wave->sample_bytes - 2);
}

void wave_read_frame(const struct wave *wave, const uint8_t *frame, int lanes,
                     int samples[2])
{
    samples[0] = read_sample(wave, frame);
    if (wave->channels == 1) {
        samples[1] = samples[0];
        return;
    }
    samples[1] = read_sample(wave, frame + wave->sample_bytes);
    if (lanes == 1)
        samples[0] = (samples[0] + samples[1]) / 2;
}

/* ---- times ---- */

uint32_t wave_milliseconds(const struct wave *wave, uint32_t frames)
{
    uint64_t time = (uint64_t)frames * 1000 / wave->rate;

    return time > UINT32_MAX ? UINT32_MAX : time;
}

uint32_t wave_frame_at(const struct wave *wave, uint32_t milliseconds)
{
    uint64_t frame = (uint64_t)milliseconds * wave->rate / 1000;

    return frame >= wave->frames ? wave->frames - 1 : frame;
}
