/* SPDX-License-Identifier: GPL-2.0-or-later */
/* EXIF is a TIFF file in a JPEG file: directories with entries of 12 bytes.
 * The first is about the picture, one is about how it was taken, and the
 * last about the thumbnail. Places count from the TIFF file's start. */
#include "exif.h"

#define TIFF_START      12              /* in the JPEG file */
#define FIRST_DIRECTORY 8               /* in the TIFF file */
#define ENTRY_BYTES     12
#define TIME_BYTES      20              /* "2026:12:22 23:15:00" and a 0 */

enum { TYPE_TEXT = 2, TYPE_SHORT = 3, TYPE_LONG = 4 };

enum {
    TAG_COMPRESSION = 0x0103, TAG_SOFTWARE = 0x0131, TAG_CHANGED = 0x0132,
    TAG_THUMBNAIL = 0x0201, TAG_THUMBNAIL_SIZE = 0x0202,
    TAG_MORE = 0x8769, TAG_TAKEN = 0x9003,
};

static const char software[8] = "Rockbox";

static int directory_bytes(int entries)
{
    return 2 + entries * ENTRY_BYTES + 4;
}

/* ---- writing ---- */

static uint8_t *put_short(uint8_t *out, unsigned value)
{
    *out++ = value >> 8;
    *out++ = value;
    return out;
}

static uint8_t *put_long(uint8_t *out, uint32_t value)
{
    return put_short(put_short(out, value >> 16), value & 0xffff);
}

static uint8_t *put_entry(uint8_t *out, int tag, int type, uint32_t count,
                          uint32_t value)
{
    out = put_short(out, tag);
    out = put_short(out, type);
    out = put_long(out, count);
    /* a short one stands at the left */
    return put_long(out, type == TYPE_SHORT ? value << 16 : value);
}

/* Where the parts are, in the order they are in */
struct places { int more, thumbnail_directory, software, time, thumbnail; };

static struct places plan(bool has_time, bool has_thumbnail)
{
    struct places at;

    at.more = FIRST_DIRECTORY + directory_bytes(has_time ? 3 : 1);
    at.thumbnail_directory = at.more + (has_time ? directory_bytes(1) : 0);
    at.software = at.thumbnail_directory +
                  (has_thumbnail ? directory_bytes(3) : 0);
    at.time = at.software + sizeof(software);
    at.thumbnail = at.time + (has_time ? TIME_BYTES : 0);
    return at;
}

static uint8_t *put_first_directory(uint8_t *out, const struct places *at,
                                    bool has_time, bool has_thumbnail)
{
    out = put_short(out, has_time ? 3 : 1);
    out = put_entry(out, TAG_SOFTWARE, TYPE_TEXT, sizeof(software),
                    at->software);
    if (has_time) {
        out = put_entry(out, TAG_CHANGED, TYPE_TEXT, TIME_BYTES, at->time);
        out = put_entry(out, TAG_MORE, TYPE_LONG, 1, at->more);
    }
    return put_long(out, has_thumbnail ? at->thumbnail_directory : 0);
}

static uint8_t *put_time_directory(uint8_t *out, const struct places *at)
{
    out = put_short(out, 1);
    out = put_entry(out, TAG_TAKEN, TYPE_TEXT, TIME_BYTES, at->time);
    return put_long(out, 0);
}

static uint8_t *put_thumbnail_directory(uint8_t *out, const struct places *at,
                                        size_t size)
{
    enum { IS_JPEG = 6 };

    out = put_short(out, 3);
    out = put_entry(out, TAG_COMPRESSION, TYPE_SHORT, 1, IS_JPEG);
    out = put_entry(out, TAG_THUMBNAIL, TYPE_LONG, 1, at->thumbnail);
    out = put_entry(out, TAG_THUMBNAIL_SIZE, TYPE_LONG, 1, size);
    return put_long(out, 0);
}

int exif_make(uint8_t bytes[EXIF_MOST_BYTES], const struct tm *taken,
              size_t thumbnail_size)
{
    static const uint8_t start[] = { 0xff, 0xd8, 0xff, 0xe1 };
    static const uint8_t names[] = {
        'E', 'x', 'i', 'f', 0, 0, 'M', 'M', 0, 42, 0, 0, 0, FIRST_DIRECTORY
    };
    const struct places at = plan(taken != NULL, thumbnail_size != 0);
    uint8_t *out = bytes;

    memcpy(out, start, sizeof(start));
    out = put_short(out + sizeof(start), 2 + 6 + at.thumbnail +
                                         thumbnail_size);
    memcpy(out, names, sizeof(names));
    out = put_first_directory(out + sizeof(names), &at, taken != NULL,
                              thumbnail_size != 0);
    if (taken)
        out = put_time_directory(out, &at);
    if (thumbnail_size)
        out = put_thumbnail_directory(out, &at, thumbnail_size);
    memcpy(out, software, sizeof(software));
    out += sizeof(software);
    if (taken) {
        rb->snprintf((char *)out, TIME_BYTES, "%04d:%02d:%02d %02d:%02d:%02d",
                     taken->tm_year + 1900, taken->tm_mon + 1, taken->tm_mday,
                     taken->tm_hour, taken->tm_min, taken->tm_sec);
        out += TIME_BYTES;
    }
    return out - bytes;
}

/* ---- reading ---- */

/* `count` (up to 4) bytes at a place in the TIFF file; 0 beyond its end */
static uint32_t read_number(int file, uint32_t place, int count)
{
    uint8_t bytes[4];
    uint32_t value = 0;

    if (rb->lseek(file, TIFF_START + place, SEEK_SET) < 0 ||
        rb->read(file, bytes, count) != count)
        return 0;
    for (int i = 0; i < count; i++)
        value = value << 8 | bytes[i];
    return value;
}

bool exif_find_thumbnail(int file, uint32_t *place, uint32_t *size)
{
    uint8_t start[TIFF_START + 2];
    uint32_t directory;

    *place = *size = 0;
    if (rb->lseek(file, 0, SEEK_SET) != 0 ||
        rb->read(file, start, sizeof(start)) != (ssize_t)sizeof(start) ||
        rb->memcmp(start + 6, "Exif\0\0MM", 8))
        return false;
    directory = FIRST_DIRECTORY +
                directory_bytes(read_number(file, FIRST_DIRECTORY, 2)) - 4;
    directory = read_number(file, directory, 4);
    if (!directory || directory > EXIF_MOST_BYTES)
        return false;

    int entries = MIN(read_number(file, directory, 2), 16u);
    for (int i = 0; i < entries; i++) {
        uint32_t entry = directory + 2 + i * ENTRY_BYTES;
        uint32_t tag = read_number(file, entry, 2);

        if (tag == TAG_THUMBNAIL)
            *place = TIFF_START + read_number(file, entry + 8, 4);
        else if (tag == TAG_THUMBNAIL_SIZE)
            *size = read_number(file, entry + 8, 4);
    }
    return *place > TIFF_START && *size > 0 && *size <= EXIF_MOST_THUMBNAIL;
}
