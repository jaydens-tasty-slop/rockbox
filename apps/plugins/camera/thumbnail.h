/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The small picture in a photo's file, for lists: what the preview showed
 * last. */
#ifndef CAMERA_THUMBNAIL_H
#define CAMERA_THUMBNAIL_H

#include "lib/ui/ui_rect.h"

/* These rows of the framebuffer as a JPEG file. Returns its size; 0: there
 * is none. */
size_t thumbnail_make(struct rect picture, void *memory, size_t size);

#endif
