/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The pictures in the folder that the file browser shows, in its order. */
#ifndef IMAGEVIEWER_FOLDER_H
#define IMAGEVIEWER_FOLDER_H

#include "plugin.h"

/* Starts at a picture. One that is not in the browser's folder is alone. */
void folder_open(const char *path);
/* The same, but without the folder around it. */
void folder_open_alone(const char *path);
const char *folder_path(void);
const char *folder_name(void);          /* the path's last part */
/* Goes `direction` (1 or -1) to another picture, around the end; false if
 * there is no other. */
bool folder_move(int direction);
int folder_count(void);
int folder_number(void);                /* from 1 */

#endif
