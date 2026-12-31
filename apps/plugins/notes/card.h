/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Names for the notes' files. ui_files.h writes them. */
#ifndef NOTES_CARD_H
#define NOTES_CARD_H

#include "plugin.h"
#include "lib/ui/ui_files.h"

/* For reading files a piece at a time, whoever does it: nothing lasts in it */
extern char card_buffer[512];

/* Is there room in the name for what a file is called while it is written? */
bool card_can_write(const char *path);
/* A path in the folder for a file of that name, or "name 2" and so on:
 * nothing is there yet. false: none was found. */
bool card_free_path(char path[MAX_PATH], const char *folder,
                    const char *name);
/* A name for a file from what the user has written, without its ending */
void card_name_from_title(char *name, int size, const char *title);

/* To a folder, which is made if need be, under a free name. `path` is where
 * the file is then. false: it is where it was, but a second one may be in the
 * folder, too. */
bool card_move_to(char path[MAX_PATH], const char *folder);

#endif
