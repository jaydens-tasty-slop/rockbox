/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The album list's file: a header, the albums, their keys' names, a table of
 * numbers for each order, and the marks. The header is written last, so a
 * file that was cut short has none. */
#ifndef COVERS_ALBUM_FILE_H
#define COVERS_ALBUM_FILE_H

#include "album_list.h"

#define ALBUM_FILE       PLUGIN_DATA_DIR "/covers.lst"
#define ALBUM_FILE_MAGIC 0x43564c31     /* "CVL1" */

struct album_file_header {
    uint32_t magic, stamp;
    int32_t count;
    int32_t mark_count[ORDER_COUNT];
    uint32_t sum;               /* of what is above */
};

static inline uint32_t album_header_sum(const struct album_file_header *header)
{
    return rb->crc_32(header, offsetof(struct album_file_header, sum),
                      0xffffffff);
}

static inline int32_t album_offset(int number)
{
    return sizeof(struct album_file_header) + number * sizeof(struct album);
}

static inline int32_t names_offset(int count)
{
    return album_offset(count);
}

static inline int32_t order_offset(int count, enum album_order order)
{
    return names_offset(count) + count * sizeof(uint32_t) +
           order * count * sizeof(uint16_t);
}

static inline int32_t marks_offset(int count, enum album_order order)
{
    return order_offset(count, ORDER_COUNT) +
           order * MAX_MARKS * sizeof(struct album_mark);
}

#endif
