/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What an app keeps between two runs: one struct in one file, behind a
 * version and a checksum. */
#ifndef TABLETOP_SAFE_FILE_H
#define TABLETOP_SAFE_FILE_H

#include "plugin.h"

/* `name` has no directory. false: there is no such file, or it is damaged or
 * of another version or size; *data is rubbish then. */
bool safe_file_read(const char *name, uint32_t version, void *data,
                    size_t size);

/* safe_file_read() failed because of the card: the file may be whole. Then
 * nothing is written, as it would go over what couldn't be read. */
bool safe_file_is_unread(void);

/* Writes nothing if the file holds the same already. false: it failed; the
 * next time finds the old or the new one. */
bool safe_file_write(const char *name, uint32_t version, const void *data,
                     size_t size);

#endif
