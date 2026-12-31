/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The MD5 checksum of one file, worked out in small steps. */
#ifndef FILETOOLS_HASH_H
#define FILETOOLS_HASH_H

#include "plugin.h"
#include "lib/md5.h"

#define HASH_SIZE (MD5_STRING_LENGTH + 1)

enum hash_state { HASH_RUNNING, HASH_DONE, HASH_FAILED };

/* false: the file can't be opened */
bool hash_start(const char *path);
enum hash_state hash_step(void);
/* At any time, also when none runs */
void hash_stop(void);
/* 32 small hexadecimal digits, once it is done */
const char *hash_text(void);

/* Of the file: how far it is and how long it is */
uint32_t hash_bytes_done(void);
uint32_t hash_bytes_total(void);

#endif
