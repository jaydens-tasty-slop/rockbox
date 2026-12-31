/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "card_save.h"
#include "lib/ui/ui_saved.h"

static struct { uint32_t version, size, checksum; } header;
static struct ui_saved file = { .parts = { { &header, sizeof(header) } } };

static uint32_t checksum(const void *data, size_t size)
{
    return rb->crc_32(data, size, 0xFFFFFFFF);
}

bool card_save_read(const char *path, uint32_t version, void *data,
                    size_t size)
{
    file.path = path;
    file.parts[1].data = data;
    file.parts[1].size = size;
    return ui_saved_load(&file) && header.version == version &&
           header.size == size && header.checksum == checksum(data, size);
}

bool card_save_is_unread(void)
{
    return file.is_unread;
}

bool card_save_write(uint32_t version)
{
    header.version = version;
    header.size = file.parts[1].size;
    header.checksum = checksum(file.parts[1].data, header.size);
    return ui_saved_store(&file) == UI_FILE_SAVED;
}
