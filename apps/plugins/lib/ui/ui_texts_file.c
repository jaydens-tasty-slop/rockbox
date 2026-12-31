/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "plugin.h"
#include "ui_texts_file.h"

static bool read_all(int file, void *to, size_t size)
{
    return rb->read(file, to, size) == (ssize_t)size;
}

static bool find_place(int file, uint32_t key, struct ui_texts_place *place)
{
    struct ui_texts_file_header header;

    if (rb->lseek(file, 0, SEEK_SET) < 0 ||
        !read_all(file, &header, sizeof(header)) ||
        rb->memcmp(header.magic, UI_TEXTS_MAGIC, sizeof(header.magic)) ||
        header.version != UI_TEXTS_VERSION ||
        header.apps > UI_TEXTS_MOST_APPS)
        return false;
    for (int i = 0; i < header.apps; i++) {
        if (!read_all(file, place, sizeof(*place)))
            return false;
        if (place->key == key)
            return true;
    }
    return false;
}

static uint32_t part_checksum(const struct ui_texts_part *part, size_t size)
{
    return rb->crc_32r((const char *)part + UI_TEXTS_CHECKED_FROM,
                       size - UI_TEXTS_CHECKED_FROM, 0xffffffff);
}

const struct ui_texts_part *
ui_texts_read(int file, const struct ui_text_table *english,
              struct ui_texts_memory *memory)
{
    struct ui_texts_place place;

    if (!find_place(file, english->key, &place) ||
        place.size <= sizeof(struct ui_texts_part) ||
        place.size > memory->size ||
        rb->lseek(file, place.offset, SEEK_SET) != (off_t)place.offset)
        return NULL;

    size_t start = ALIGN_DOWN(memory->size - place.size, sizeof(uint32_t));
    struct ui_texts_part *part = (void *)(memory->start + start);
    if (!read_all(file, part, place.size) ||
        !ui_texts_part_is_good(part, place.size,
                               part_checksum(part, place.size), english))
        return NULL;
    memory->size = start;
    return part;
}
