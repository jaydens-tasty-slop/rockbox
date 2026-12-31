/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The gallery's list, and the pictures near the present one ready to show.
 * All of it is in the audio memory, so the camera has to be off. */
#ifndef CAMERA_GALLERY_PICTURES_H
#define CAMERA_GALLERY_PICTURES_H

#include "picture_file.h"

enum picture_state {
    PICTURE_WAITS,                      /* not read yet */
    PICTURE_IS_ROUGH,                   /* from the small one in the file */
    PICTURE_IS_READY,
    PICTURE_IS_BAD,                     /* it can't be read */
};

/* Reads the folder. Pictures will be up to width x height. false: there is
 * not even memory for one. */
bool gallery_open(int width, int height);

int gallery_count(void);
const struct shot *gallery_shot(int index);
/* The picture as far as it is there */
enum picture_state gallery_picture(int index, struct loaded_picture *picture);

/* Read what is needed most when this one shows. false: nothing is left to
 * do. Otherwise *index says which one is better now. A large picture takes
 * its time. */
bool gallery_load_next(int shown, int *index);

/* Delete it from the card and the list */
bool gallery_delete(int index);

#endif
