/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Reads a picture, or a video's first one, from the card at the size it is
 * shown at. */
#ifndef CAMERA_PICTURE_FILE_H
#define CAMERA_PICTURE_FILE_H

#include "roll.h"

/* What reading takes besides the picture itself */
#define PICTURE_WORK_SIZE (64 * 1024)

enum picture_detail {
    PICTURE_ROUGH,              /* from the small one in the file; fast */
    PICTURE_FINE,
};

struct loaded_picture { fb_data *pixels; int width, height; };

/* As large as fits in width x height. `work` holds that and
 * PICTURE_WORK_SIZE; the pixels are in it afterwards. false: it can't be
 * read, or there is no small one. */
bool picture_load(const struct shot *shot, enum picture_detail detail,
                  int width, int height, void *work, size_t work_size,
                  struct loaded_picture *picture);

#endif
