/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The notes in a folder: pinned ones first, then the newest. */
#ifndef NOTES_FOLDER_H
#define NOTES_FOLDER_H

#include "summary.h"

/* Read the folder again. The memory holds the names; another use of it ends
 * that. Returns false if some notes didn't fit. */
bool folder_read(const char *path, char *memory, size_t size);

int folder_count(void);
/* The name of its file */
const char *folder_name(int index);
bool folder_is_pinned(int index);
void folder_path(int index, char path[MAX_PATH]);
/* The note in that file, or -1 */
int folder_find(const char *path);

/* What is in the note, if it has been read; else NULL, and folder_summarize()
 * reads it */
const struct summary *folder_summary(int index);
void folder_summarize(int index);

#endif
