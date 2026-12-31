/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Opening a file as Rockbox's file browser does: a song plays with the
 * others in its folder, a playlist plays, and the rest opens in the app that
 * shows it. The app is left for that. */
#ifndef FILETOOLS_OPEN_FILE_H
#define FILETOOLS_OPEN_FILE_H

#include "file_kind.h"

/* "Play" or "Open" */
const char *open_file_verb(enum file_kind kind);
/* false: nothing happened, and it was said why */
bool open_file(const char *path);
#endif
