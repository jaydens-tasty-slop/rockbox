/* SPDX-License-Identifier: GPL-2.0-or-later */
/* For the decoders that make a picture in the display's format at 1/1, 1/2 ...
 * 1/64 of its size: keeps the finished ones for as long as there is room. */
#ifndef IMAGEVIEWER_SMALL_PICTURES_H
#define IMAGEVIEWER_SMALL_PICTURES_H

#include "plugin.h"
#include "imageviewer.h"

#define SMALL_PICTURE_SIZES 7

/* Memory for pictures, which has none yet. */
void small_pictures_start(void *memory, size_t size);
size_t small_pictures_memory(void);

int small_picture_index(int divisor);   /* 0 for 1/1, 1 for 1/2 ... */
fb_data *small_picture_find(int divisor);       /* NULL if it isn't there */

/* Room to make a picture in, aligned for anything. The finished ones go if
 * there is none; NULL if that isn't enough either. */
void *small_picture_room(size_t size);
/* It is finished, and its pixels are at the start of the room. */
void small_picture_keep(int divisor, int width, int height);

/* For the decoder: info->data is the pixels. */
void small_picture_draw(struct image_info *info, int x, int y, int width, int height);

#endif
