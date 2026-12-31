/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Writes a video: Motion JPEG and 16-bit mono sound in an AVI file.
 *
 *     avi_begin(&writer, path, &format, &memory);
 *     avi_begin_picture(&writer);
 *     avi_add_bytes(&writer, bytes, count);           (again...)
 *     avi_end_picture(&writer, true);
 *     avi_add_sound(&writer, samples, count);
 *     block_file_checkpoint(&writer.file);            (every few seconds)
 *     result = avi_finish(&writer);
 *
 * A picture's length stands before it, and is known only behind it. Its
 * start is held in memory meanwhile, so filling the length in costs nothing;
 * only a picture larger than a block makes the writer go back on the card.
 * That takes no more memory than a buffer for one picture would, and no
 * picture is too large.
 *
 * There is one picture for every frame of the format's rate, so a missing
 * one is said so with avi_add_missing_picture() and the time goes on right.
 *
 * What is in the file at the last checkpoint is safe if the player stops for
 * any reason: players that need no index show it as it is, and
 * avi_repair.h gives it its index. */
#ifndef CAMERA_AVI_WRITER_H
#define CAMERA_AVI_WRITER_H

#include "block_file.h"

/* Files end about here: old software takes sizes for signed numbers */
#define AVI_MOST_BYTES   0x7f000000u
#define AVI_MOST_PICTURE 0x400000u

struct avi_format {
    int width, height;
    int frames_per_second;
    int samples_per_second;             /* 0: no sound */
};

/* The index lists every picture and piece of sound. It is kept in parts in
 * the file while it grows, so this is enough for any file. */
#define AVI_PART_ENTRIES 1024
#define AVI_MOST_PARTS   512

struct avi_index {
    uint32_t entries[AVI_PART_ENTRIES]; /* the part that isn't full yet */
    uint32_t places[AVI_MOST_PARTS];    /* where the full ones are */
};

struct avi_memory {
    uint8_t *buffer;                    /* for the block_file */
    size_t size;
    struct avi_index *index;            /* not needed to repair */
};

struct avi_writer {
    struct block_file file;
    struct avi_format format;
    struct avi_index *index;
    uint32_t picture_start;
    uint32_t pictures, samples;
    int entry_count, part_count;
    uint32_t skipped;                   /* entries that are no lines */
};

enum avi_result {
    AVI_DONE,
    AVI_NOT_INDEXED,                    /* plays, but seeks slowly */
    AVI_EMPTY,                          /* nothing worth keeping */
    AVI_FAILED,
};

/* These return false once nothing more can be written: finish then */
bool avi_begin(struct avi_writer *writer, const char *path,
               const struct avi_format *format,
               const struct avi_memory *memory);
bool avi_begin_picture(struct avi_writer *writer);
bool avi_add_bytes(struct avi_writer *writer, const void *bytes,
                   size_t count);
/* keep: false throws it away again, and it doesn't count */
bool avi_end_picture(struct avi_writer *writer, bool keep);
bool avi_add_missing_picture(struct avi_writer *writer);
bool avi_add_sound(struct avi_writer *writer, const int16_t *samples,
                   int count);
enum avi_result avi_finish(struct avi_writer *writer);

/* What the file takes on the card when it is finished now */
uint32_t avi_size(const struct avi_writer *writer);

#endif
