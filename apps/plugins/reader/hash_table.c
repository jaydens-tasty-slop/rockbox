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
#include "hash_table.h"
#include "reader_io.h"

_Static_assert(HASH_SLOTS > HASH_LIMIT + HASH_LIMIT / 6, "the table would get too full");

struct hash_table *hash_table_start(struct inflate_memory *memory)
{
    memset(memory, 0, sizeof(*memory));
    return (struct hash_table *)memory;
}

/* The key's slot, or the free one where it would go. */
static struct hash_slot *slot_for(struct hash_table *table, uint32_t key)
{
    uint32_t number = key % HASH_SLOTS;
    while (table->slots[number].key && table->slots[number].key != key)
        number = (number + 1) % HASH_SLOTS;
    return &table->slots[number];
}

void hash_table_add(struct hash_table *table, uint32_t key, uint32_t value)
{
    struct hash_slot *slot = slot_for(table, key);
    if (!slot->key)
        *slot = (struct hash_slot){ key, value };
}

uint32_t *hash_table_find(struct hash_table *table, uint32_t key)
{
    struct hash_slot *slot = slot_for(table, key);
    return slot->key ? &slot->value : NULL;
}
