/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Properties: its screens. */
#ifndef FILETOOLS_PROPERTIES_H
#define FILETOOLS_PROPERTIES_H

#include "core_ui.h"
#include "facts.h"
#include "numbers.h"
#include "paths.h"
#include "rows.h"

/* Size, date and attributes. false: there is no such file or folder */
bool file_info_read(const char *path, struct dirinfo *info);

/* ---- a file (screen_file.c) ---- */

extern const struct ui_screen file_screen;
/* What file_screen shows. false: it isn't there */
bool file_prepare(const char *path);

/* ---- a folder (screen_folder.c) ---- */

extern const struct ui_screen folder_screen;
void folder_prepare(const char *path);

/* ---- checksums ---- */

/* Work out a file's checksum and show it, beside what it should be if there
 * is a list that says so (screen_checksum.c) */
void checksum_show(const char *path);
/* Check the files in a list, or write a list of a folder's files
 * (screen_check_list.c) */
void check_list_show(const char *list);
void write_list_show(const char *folder);

#endif
