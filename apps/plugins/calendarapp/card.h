/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Changing a part of a file, which is never half written. */
#ifndef CALENDAR_CARD_H
#define CALENDAR_CARD_H

#include "plugin.h"
#include "lib/ui/ui_files.h"

#define COPY_SIZE 2048

/* For reading and copying files; nothing keeps anything in it */
extern char copy_buffer[COPY_SIZE];

/* Put `text` in the place of `size` bytes at `offset`; the rest stays as it
 * is. A file that doesn't exist is made. A half saved file, whenever that
 * was, has to be recovered and read again: what is where has changed. */
enum ui_file_result card_replace(const char *path, uint32_t offset,
                                 uint32_t size, const char *text, int length);

/* The size of a file and its last byte; 0 if there is no such file */
uint32_t card_file_size(const char *path, char *last_byte);

#endif
