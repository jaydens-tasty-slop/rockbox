/* SPDX-License-Identifier: GPL-2.0-or-later */
/* All the memory the app uses, in one place.
 *
 *     of its own          card_buffer   32 KB  two blocks for the file that
 *                                              is written
 *                         video_index    6 KB  the index of a video
 *     of the audio memory, always
 *                         the app itself: it is an overlay (arena.h)
 *                         what the plugin that started it had, first
 *     of the rest of it, while the camera is open
 *                         the camera's  camera_memory(), first
 *                         the rest       may be nothing: a picture just taken
 *                                        is made small there if it is enough
 *     of the rest of it, while it is closed
 *                         the gallery: pictures ready to show, as many as
 *                         fit, and the list of them (gallery_pictures.c)
 *
 * Taking the audio memory stops the music, so the user is asked first
 * (start/start.c). */
#ifndef CAMERA_MEMORY_H
#define CAMERA_MEMORY_H

#include "avi_writer.h"

#define CARD_BUFFER_SIZE (32 * 1024)

extern const struct avi_memory video_memory;    /* both of the app's own */

/* false: there is too little for the camera */
bool memory_take(void);
/* The camera is closed for good */
void memory_give_back(void);

/* What is free of the audio memory, from `used` bytes on, aligned; *size: how much it is */
void *memory_after(size_t used, size_t *size);

#endif
