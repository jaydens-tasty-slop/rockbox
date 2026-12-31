/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What a file is, by its name. */
#ifndef FILETOOLS_FILE_KIND_H
#define FILETOOLS_FILE_KIND_H

#include "plugin.h"

enum file_kind {
    KIND_FOLDER, KIND_MUSIC, KIND_PLAYLIST, KIND_PICTURE, KIND_TEXT,
    KIND_VIDEO, KIND_CHECKSUMS, KIND_OTHER, KIND_COUNT
};

/* For a file; a folder is known by its attribute */
enum file_kind kind_of_file(const char *name);
/* "Picture" */
const char *kind_name(const char *name);
/* "Picture, .jpg"; the type is left out for a name without one */
char *kind_describe(char *text, size_t size, const char *name);

#endif
