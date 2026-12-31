/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A small file with one struct in it: an app's results and settings. */
#ifndef TILT_SAVED_H
#define TILT_SAVED_H

#include "plugin.h"

/* false, and `data` as it was, if there is no such file or it is damaged,
 * of another version or of another size. `name` has no directory. */
bool saved_read(const char *name, unsigned version, void *data, size_t size);

/* Writes nothing if the file holds the same already, or if it couldn't be
 * read. false: it may not be saved. */
bool saved_write(const char *name, unsigned version, void *data, size_t size);

#endif
