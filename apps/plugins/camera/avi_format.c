/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The first 512 bytes of our AVI files. */
#include "avi_format.h"

/* In the padding: this header is ours, and where its fields are is known */
#define SIGNATURE      "Rockbox Camera 1"
#define SIGNATURE_SIZE 16

/* Where avi_read_header() finds things */
enum {
    AT_PICTURES = 48, AT_RATE = 132, AT_WIDTH = 176, AT_HEIGHT = 180,
    AT_SOUND_RATE = 300, AT_SIGNATURE = 480,
};

uint32_t avi_read_word(const uint8_t *bytes)
{
    return bytes[0] | bytes[1] << 8 | bytes[2] << 16 |
           (uint32_t)bytes[3] << 24;
}

void avi_put_word(uint8_t *bytes, uint32_t word)
{
    for (int i = 0; i < 4; i++)
        bytes[i] = word >> (8 * i);
}

/* Two numbers of 16 bits */
#define PAIR(low, high) ((uint32_t)(low) | (uint32_t)(high) << 16)

static uint8_t *put_words(uint8_t *out, const uint32_t *words, int count)
{
    for (int i = 0; i < count; i++, out += 4)
        avi_put_word(out, words[i]);
    return out;
}

#define MAIN_HEADER_SIZE   56
#define STREAM_HEADER_SIZE 56
#define PICTURE_INFO_SIZE  40
#define SOUND_INFO_SIZE    16
#define HAS_INDEX          0x10
#define IS_INTERLEAVED     0x100

/* The sizes of the lists, without their own id and size */
#define PICTURE_LIST_SIZE (4 + 8 + STREAM_HEADER_SIZE + 8 + PICTURE_INFO_SIZE)
#define SOUND_LIST_SIZE   (4 + 8 + STREAM_HEADER_SIZE + 8 + SOUND_INFO_SIZE)

static uint8_t *put_file_header(uint8_t *out, const struct avi_writer *writer,
                                bool indexed, uint32_t riff_size)
{
    const struct avi_format *format = &writer->format;
    bool sound = format->samples_per_second != 0;
    uint32_t lists = 4 + 8 + MAIN_HEADER_SIZE + 8 + PICTURE_LIST_SIZE +
                     (sound ? 8 + SOUND_LIST_SIZE : 0);
    const uint32_t words[] = {
        AVI_ID("RIFF"), riff_size, AVI_ID("AVI "),
        AVI_ID("LIST"), lists, AVI_ID("hdrl"),
        AVI_ID("avih"), MAIN_HEADER_SIZE,
        1000000 / format->frames_per_second,
        0, 0, IS_INTERLEAVED | (indexed ? HAS_INDEX : 0),
        writer->pictures, 0, sound ? 2 : 1,
        0, format->width, format->height, 0, 0, 0, 0,
    };
    return put_words(out, words, ARRAYLEN(words));
}

static uint8_t *put_picture_header(uint8_t *out,
                                   const struct avi_writer *writer)
{
    const struct avi_format *format = &writer->format;
    const uint32_t words[] = {
        AVI_ID("LIST"), PICTURE_LIST_SIZE, AVI_ID("strl"),
        AVI_ID("strh"), STREAM_HEADER_SIZE, AVI_ID("vids"), AVI_ID("MJPG"),
        0, 0, 0, 1, format->frames_per_second, 0, writer->pictures,
        0, 0xffffffff, 0, 0, PAIR(format->width, format->height),
        AVI_ID("strf"), PICTURE_INFO_SIZE, PICTURE_INFO_SIZE,
        format->width, format->height, PAIR(1, 24), AVI_ID("MJPG"),
        format->width * format->height * 3, 0, 0, 0, 0,
    };
    return put_words(out, words, ARRAYLEN(words));
}

static uint8_t *put_sound_header(uint8_t *out,
                                 const struct avi_writer *writer)
{
    enum { SAMPLE_BYTES = sizeof(int16_t), PCM = 1, CHANNELS = 1 };
    uint32_t rate = writer->format.samples_per_second;
    const uint32_t words[] = {
        AVI_ID("LIST"), SOUND_LIST_SIZE, AVI_ID("strl"),
        AVI_ID("strh"), STREAM_HEADER_SIZE, AVI_ID("auds"), 0,
        0, 0, 0, 1, rate, 0, writer->samples,
        rate * SAMPLE_BYTES, 0xffffffff, SAMPLE_BYTES, 0, 0,
        AVI_ID("strf"), SOUND_INFO_SIZE, PAIR(PCM, CHANNELS), rate,
        rate * SAMPLE_BYTES, PAIR(SAMPLE_BYTES, 8 * SAMPLE_BYTES),
    };
    return put_words(out, words, ARRAYLEN(words));
}

void avi_make_header(uint8_t header[AVI_HEADER_SIZE],
                     const struct avi_writer *writer, uint32_t movie_end,
                     uint32_t file_size)
{
    uint8_t *movie = header + AVI_HEADER_SIZE - 12, *out;
    bool finished = movie_end != 0;

    memset(header, 0, AVI_HEADER_SIZE);
    out = put_file_header(header, writer, file_size > movie_end,
                          finished ? file_size - 8 : 0);
    out = put_picture_header(out, writer);
    if (writer->format.samples_per_second)
        out = put_sound_header(out, writer);

    /* padding up to the list of the pictures and the sound */
    avi_put_word(out, AVI_ID("JUNK"));
    avi_put_word(out + 4, movie - out - 8);
    memcpy(header + AT_SIGNATURE, SIGNATURE, SIGNATURE_SIZE);

    avi_put_word(movie, AVI_ID("LIST"));
    avi_put_word(movie + 4, finished ? movie_end - AVI_HEADER_SIZE + 4 : 0);
    avi_put_word(movie + 8, AVI_ID("movi"));
}

bool avi_read_header(const uint8_t header[AVI_HEADER_SIZE],
                     struct avi_format *format, uint32_t *pictures)
{
    if (avi_read_word(header) != AVI_ID("RIFF") ||
        rb->memcmp(header + AT_SIGNATURE, SIGNATURE, SIGNATURE_SIZE))
        return false;
    *format = (struct avi_format){
        .width = avi_read_word(header + AT_WIDTH),
        .height = avi_read_word(header + AT_HEIGHT),
        .frames_per_second = avi_read_word(header + AT_RATE),
        /* the padding is here in a file without sound */
        .samples_per_second = avi_read_word(header + AT_SOUND_RATE),
    };
    *pictures = avi_read_word(header + AT_PICTURES);
    return format->frames_per_second > 0;
}
