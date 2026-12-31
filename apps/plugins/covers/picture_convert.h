/* SPDX-License-Identifier: GPL-2.0-or-later */
/* From a JPEG or BMP of any size to the two small pictures in the picture
 * file, square: what is too wide or too high is cut off at both sides. */
#ifndef COVERS_PICTURE_CONVERT_H
#define COVERS_PICTURE_CONVERT_H

#include "picture_source.h"

enum convert_result {
    CONVERT_DONE,               /* the rows are in the picture file */
    CONVERT_BAD_PICTURE,        /* damaged, or of a kind that can't be read */
    CONVERT_STOPPED,
};

/* `work`: WORK_BYTES at least. keep_going() is asked after every row and may
 * wait; when it says no, the rest is given up. */
enum convert_result picture_convert(const struct picture_source *source,
                                    void *work, size_t work_size,
                                    bool (*keep_going)(void));

#endif
