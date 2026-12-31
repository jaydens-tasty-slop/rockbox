/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The newest picture, small and round, for the button that opens the
 * gallery. */
#ifndef CAMERA_LAST_PICTURE_H
#define CAMERA_LAST_PICTURE_H

#include "lib/ui/ui.h"

#define LAST_PICTURE_SIZE (UI_SMALL ? 28 : 52)

/* Read it again, with the audio memory after `used` bytes. If that is too
 * little only a sign is drawn. */
void last_picture_load(size_t used);
/* It grows into its place: call when a new one has been taken */
void last_picture_pop(void);

void last_picture_draw(struct rect r, int id);

#endif
