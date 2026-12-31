/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the writer and the repair know about our AVI files. */
#ifndef CAMERA_AVI_FORMAT_H
#define CAMERA_AVI_FORMAT_H

#include "avi_writer.h"

#define AVI_ID(text) \
    ((uint32_t)(text)[0] | (uint32_t)(text)[1] << 8 | \
     (uint32_t)(text)[2] << 16 | (uint32_t)(text)[3] << 24)

#define AVI_PICTURE   AVI_ID("00dc")
#define AVI_SOUND     AVI_ID("01wb")
/* Parts of the index, and pictures that broke off: players skip those */
#define AVI_OTHER     AVI_ID("JUNK")

/* The header is as long in every file: the first picture's chunk is here */
#define AVI_HEADER_SIZE 512
/* The index counts from the word before that, "movi" */
#define AVI_INDEX_START 4

/* Every chunk starts with its id and its size, and takes an even number of
 * bytes */
#define AVI_CHUNK_HEADER 8
static inline uint32_t avi_chunk_bytes(uint32_t size)
{
    return AVI_CHUNK_HEADER + size + (size & 1);
}

/* One line of the index at the end of the file */
#define AVI_INDEX_LINE 16

/* The header for the writer's format and counts. `movie_end`: where the
 * index starts; 0: the file isn't finished. */
void avi_make_header(uint8_t header[AVI_HEADER_SIZE],
                     const struct avi_writer *writer, uint32_t movie_end,
                     uint32_t file_size);
/* The format in a header of ours. false: it is another program's file.
 * *pictures: 0 while it isn't finished, and needs a repair. */
bool avi_read_header(const uint8_t header[AVI_HEADER_SIZE],
                     struct avi_format *format, uint32_t *pictures);

/* Little-endian, wherever it is */
uint32_t avi_read_word(const uint8_t *bytes);
void avi_put_word(uint8_t *bytes, uint32_t word);

/* The last part of the file, for the writer and the repair: the index, and
 * then the header. If the index doesn't fit on the card the file is
 * completed without. */
void avi_append_index_header(struct avi_writer *writer, uint32_t lines);
void avi_append_index_line(struct avi_writer *writer, uint32_t id,
                           uint32_t offset, uint32_t size);
enum avi_result avi_complete(struct avi_writer *writer, uint32_t movie_end);

#endif
