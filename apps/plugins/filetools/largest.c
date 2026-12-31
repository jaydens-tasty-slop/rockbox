/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "largest.h"

const char *largest_name(const struct largest *largest, int index)
{
    return largest->names + largest->items[index].name;
}

static void drop_smallest(struct largest *largest)
{
    int name = largest->items[--largest->count].name;
    int size = rb->strlen(largest->names + name) + 1;

    largest->names_used -= size;
    rb->memmove(largest->names + name, largest->names + name + size,
                largest->names_used - name);
    for (int i = 0; i < largest->count; i++)
        if (largest->items[i].name > name)
            largest->items[i].name -= size;
}

void largest_add(struct largest *largest, const char *name,
                 enum file_kind kind, uint64_t bytes)
{
    int size = rb->strlen(name) + 1, place;

    while (largest->count == LARGEST_COUNT ||
           largest->names_used + size > LARGEST_NAMES_SIZE) {
        if (largest->items[largest->count - 1].bytes >= bytes)
            return;
        drop_smallest(largest);
    }
    for (place = largest->count; place > 0; place--) {
        if (largest->items[place - 1].bytes >= bytes)
            break;
        largest->items[place] = largest->items[place - 1];
    }
    largest->items[place] = (struct largest_item){
        .bytes = bytes, .name = largest->names_used, .kind = kind,
    };
    rb->strcpy(largest->names + largest->names_used, name);
    largest->names_used += size;
    largest->count++;
}
