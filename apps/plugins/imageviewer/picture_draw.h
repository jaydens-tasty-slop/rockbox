/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Puts a decoded picture on the display. All pixels of pictures go through
 * here. */
#ifndef IMAGEVIEWER_PICTURE_DRAW_H
#define IMAGEVIEWER_PICTURE_DRAW_H

#include "imageviewer.h"

/* The part of the decoded picture from info->x, info->y, pixel for pixel. */
void picture_draw_plain(const struct image_decoder *decoder, struct image_info *info);
/* All of the decoded picture made smaller to width x height, in the middle of
 * the screen. */
void picture_draw_fitted(const struct image_decoder *decoder, struct image_info *info,
                         int width, int height);

#endif
