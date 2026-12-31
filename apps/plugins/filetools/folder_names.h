/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The folders in a folder, for a list to choose from. It holds a piece of
 * them, and reads the folder again when others are asked for; if all fit
 * they are in order. */
#ifndef FILETOOLS_FOLDER_NAMES_H
#define FILETOOLS_FOLDER_NAMES_H

#include "plugin.h"

/* Count them. false: the folder can't be opened, and the ones before stay */
bool folder_names_open(const char *path);
int folder_names_count(void);
const char *folder_names_get(int index);

#endif
