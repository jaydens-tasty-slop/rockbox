/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 The Rockbox YP3 port
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/
/* A table from hashes to numbers, for indexing a book in one pass over each
 * of its lists. It lives in memory that is lent for a moment. */
#ifndef READER_HASH_TABLE_H
#define READER_HASH_TABLE_H

#include <stdbool.h>
#include <stdint.h>
#include "../lib/small_inflate.h"

struct hash_slot
{
    uint32_t key;                   /* 0: free */
    uint32_t value;
};

#define HASH_SLOTS  (sizeof(struct inflate_memory) / sizeof(struct hash_slot))
/* Lists are cut at this length, so the table always has free slots. */
#define HASH_LIMIT  3800

struct hash_table
{
    struct hash_slot slots[HASH_SLOTS];
};

/* Takes the memory that unpacking uses. */
struct hash_table *hash_table_start(struct inflate_memory *memory);
/* The first value of a key stays. The key isn't 0. */
void hash_table_add(struct hash_table *table, uint32_t key, uint32_t value);
/* NULL if there is no such key. */
uint32_t *hash_table_find(struct hash_table *table, uint32_t key);

#endif
