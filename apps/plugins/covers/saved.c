/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "saved.h"

#define SAVED_FILE    PLUGIN_DATA_DIR "/covers.dat"
#define SAVED_VERSION 1

struct saved saved;
static struct saved on_card;

static uint32_t checksum(void)
{
    return rb->crc_32(&saved, sizeof(saved), 0xffffffff);
}

static bool read_file(void)
{
    uint32_t sum = 0;
    int fd = rb->open(SAVED_FILE, O_RDONLY);

    if (fd < 0)
        return false;
    bool whole = rb->read(fd, &saved, sizeof(saved)) == sizeof(saved) &&
                 rb->read(fd, &sum, sizeof(sum)) == sizeof(sum);
    rb->close(fd);
    return whole && saved.version == SAVED_VERSION && sum == checksum() &&
           (unsigned)saved.order < ORDER_COUNT;
}

void saved_load(void)
{
    if (!read_file())
        rb->memset(&saved, 0, sizeof(saved));
    saved.version = SAVED_VERSION;
    on_card = saved;
}

void saved_store(void)
{
    uint32_t sum = checksum();

    if (rb->memcmp(&saved, &on_card, sizeof(saved)) == 0)
        return;
    int fd = rb->open(SAVED_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0)
        return;
    rb->write(fd, &saved, sizeof(saved));
    rb->write(fd, &sum, sizeof(sum));
    rb->close(fd);
    on_card = saved;
}
