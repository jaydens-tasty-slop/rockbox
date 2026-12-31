/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Puts one still from the camera into a file. */
#ifndef CAMERA_PHOTO_H
#define CAMERA_PHOTO_H

#include "device.h"

enum photo_result {
    PHOTO_TAKEN,
    PHOTO_CARD_FULL,            /* or the card can't be written */
    PHOTO_TOO_LARGE,            /* for the camera's memory */
    PHOTO_FAILED,               /* the camera didn't finish it */
};

struct photo_order {
    const char *path;
    int quality;
    const struct tm *taken;             /* NULL: not known */
    const void *thumbnail;              /* a JPEG file */
    size_t thumbnail_size;              /* 0: there is none */
    uint8_t *buffer;                    /* for a block_file */
    size_t buffer_size;
};

/* The camera is open for stills. If it fails, no file stays. *size: of the
 * file. All of the order's memory is the app's own (camera_still()). */
enum photo_result photo_take(const struct photo_order *order, uint32_t *size);

#endif
