/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The camera's file with an EXIF part put in behind its first two bytes. */
#include "photo.h"
#include "block_file.h"
#include "exif.h"

#define START_SIZE 2                    /* 0xFF 0xD8 */

static struct block_file file;

static struct {
    int start_seen;                     /* of the camera's own first bytes */
    bool is_jpeg, is_whole;
} photo;

static void write_start(const struct photo_order *order)
{
    uint8_t bytes[EXIF_MOST_BYTES];
    size_t thumbnail_size = order->thumbnail_size;

    if (thumbnail_size > EXIF_MOST_THUMBNAIL)
        thumbnail_size = 0;             /* do without */
    block_file_append(&file, bytes, exif_make(bytes, order->taken,
                                              thumbnail_size));
    block_file_append(&file, order->thumbnail, thumbnail_size);
}

static bool take_piece(void *context, const void *bytes, size_t size)
{
    static const uint8_t start[START_SIZE] = { 0xff, 0xd8 };
    const uint8_t *from = bytes;

    (void)context;
    for (; size > 0 && photo.start_seen < START_SIZE; size--)
        if (*from++ != start[photo.start_seen++])
            photo.is_jpeg = false;
    block_file_append(&file, from, size);
    return photo.is_jpeg && !file.failed;
}

static bool take_end(void *context, size_t bytes, bool whole)
{
    (void)context;
    (void)bytes;
    photo.is_whole = whole && photo.start_seen == START_SIZE;
    return true;
}

enum photo_result photo_take(const struct photo_order *order, uint32_t *size)
{
    static const struct camera_output output = {
        .piece = take_piece, .end = take_end,
    };
    enum camera_result result;
    bool written;

    memset(&photo, 0, sizeof(photo));
    photo.is_jpeg = true;
    if (!block_file_create(&file, order->path, order->buffer,
                           order->buffer_size))
        return PHOTO_CARD_FULL;

    write_start(order);
    result = camera_still(order->quality, &output);
    *size = block_file_position(&file);
    written = block_file_close(&file);
    if (written && result == CAMERA_OK && photo.is_whole)
        return PHOTO_TAKEN;
    rb->remove(order->path);
    if (!written)
        return PHOTO_CARD_FULL;
    return result == CAMERA_TOO_LARGE ? PHOTO_TOO_LARGE : PHOTO_FAILED;
}
