/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The notes of a folder as a list, for two screens. */
#ifndef NOTES_NOTE_LIST_H
#define NOTES_NOTE_LIST_H

#include "lib/ui/ui.h"

/* Read the folder. With `new_row` there is a row for a new note at the end.
 * The note at `path` gets the focus, if it is there. */
void note_list_load(const char *folder, bool new_row, const char *path);
void note_list_draw(struct rect area);
bool note_list_event(const struct ui_event *event);
void note_list_tick(void);

/* The note of a target, or -1; the row for a new one is NOTE_LIST_NEW */
enum { NOTE_LIST_NEW = -2 };
int note_list_index(int target);

#endif
