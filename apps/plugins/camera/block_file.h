/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A file that is written in large blocks, which is what cards are fast at.
 * While a part of it is held, its start stays in memory, so that a length
 * can be filled in there once it is known. */
#ifndef CAMERA_BLOCK_FILE_H
#define CAMERA_BLOCK_FILE_H

#include "plugin.h"

struct block_file {
    char path[MAX_PATH];
    int file;                           /* -1: not open */
    bool failed;                        /* the card is full, or broken */
    bool held;
    uint8_t *buffer;                    /* two blocks */
    size_t block_size;
    size_t waiting;                     /* bytes in the buffer */
    uint32_t written;                   /* bytes before those, on the card */
};

/* `buffer` has `size` bytes, a multiple of 1024. The file is new: false if
 * it can't be made. */
bool block_file_create(struct block_file *file, const char *path,
                       uint8_t *buffer, size_t size);
/* Go on with a file at its end, after cutting it off there */
bool block_file_continue(struct block_file *file, const char *path,
                         uint8_t *buffer, size_t size, uint32_t end);

/* After a failure these do nothing: look at `failed` when it matters */
void block_file_append(struct block_file *file, const void *bytes,
                       size_t count);
void block_file_flush(struct block_file *file);
static inline uint32_t block_file_position(const struct block_file *file)
{
    return file->written + file->waiting;
}

/* From here on, keep what is appended in memory as long as it fits */
void block_file_hold(struct block_file *file);
void block_file_release(struct block_file *file);
/* Write over what is there: in memory, or going back on the card */
void block_file_patch(struct block_file *file, uint32_t position,
                      const void *bytes, size_t count);
/* Forget what came after `position`. false: it is on the card already. */
bool block_file_rewind(struct block_file *file, uint32_t position);

/* Make sure that what is on the card so far would survive a power cut */
void block_file_checkpoint(struct block_file *file);
/* false: something is missing */
bool block_file_close(struct block_file *file);

#endif
