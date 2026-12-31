/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A file's size and date: other values once it was changed or replaced. For
 * the picture maker's thread only. */
#ifndef COVERS_FILE_FACTS_H
#define COVERS_FILE_FACTS_H

#include "plugin.h"

struct file_facts { uint32_t size, changed; };

/* false: there is no such file */
bool file_facts(const char *path, struct file_facts *facts);

#endif
