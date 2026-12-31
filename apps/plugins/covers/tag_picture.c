/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "tag_picture.h"

#ifndef HAVE_ALBUMART

/* The start of a file's part, enough for what comes before the picture: its
 * type, its kind and a description */
#define LOOK_BYTES 192

static int file;

static bool read_bytes(int32_t offset, unsigned char *bytes, int count)
{
    return rb->lseek(file, offset, SEEK_SET) == offset &&
           rb->read(file, bytes, count) == count;
}

static uint32_t big_endian(const unsigned char *bytes, int count)
{
    uint32_t value = 0;

    while (count-- > 0)
        value = value << 8 | *bytes++;
    return value;
}

/* The part from `offset` on, `length` bytes, holds a picture somewhere near
 * its start: find where the JPEG begins */
static bool find_jpeg(int32_t offset, int32_t length, int32_t *picture,
                      int32_t *size)
{
    static unsigned char bytes[LOOK_BYTES];
    int count = MIN(length, LOOK_BYTES);

    if (!read_bytes(offset, bytes, count))
        return false;
    for (int i = 0; i + 2 < count; i++) {
        if (bytes[i] == 0xff && bytes[i + 1] == 0xd8 && bytes[i + 2] == 0xff) {
            *picture = offset + i;
            *size = length - i;
            return true;
        }
    }
    return false;
}

/* ---- ID3v2 ---- */

/* seven bits a byte */
static uint32_t synchsafe(const unsigned char *bytes)
{
    return bytes[0] << 21 | bytes[1] << 14 | bytes[2] << 7 | bytes[3];
}

static bool find_in_id3(const unsigned char *start, int32_t *offset,
                        int32_t *size)
{
    unsigned char frame[10];
    int version = start[3];
    int name_length = version == 2 ? 3 : 4, header = version == 2 ? 6 : 10;
    int32_t place = 10, end = 10 + synchsafe(start + 6);

    if (version > 2 && start[5] & 0x40 && read_bytes(place, frame, 4))
        place += version == 4 ? synchsafe(frame) : big_endian(frame, 4) + 4;
    while (place + header < end && read_bytes(place, frame, header) &&
           frame[0] != 0) {
        int32_t length = version == 2 ? big_endian(frame + 3, 3)
                       : version == 3 ? big_endian(frame + 4, 4)
                                      : synchsafe(frame + 4);

        if (length <= 0 || length > end - place)
            return false;
        if (rb->memcmp(frame, version == 2 ? "PIC" : "APIC", name_length) == 0
            && find_jpeg(place + header, length, offset, size))
            return true;
        place += header + length;
    }
    return false;
}

/* ---- FLAC ---- */

static bool find_in_flac(int32_t *offset, int32_t *size)
{
    enum { PICTURE_BLOCK = 6, LAST_BLOCK = 0x80 };
    unsigned char block[4] = { 0 };
    int32_t place = 4;

    while (!(block[0] & LAST_BLOCK) && read_bytes(place, block, 4)) {
        int32_t length = big_endian(block + 1, 3);

        if ((block[0] & ~LAST_BLOCK) == PICTURE_BLOCK &&
            find_jpeg(place + 4, length, offset, size))
            return true;
        place += 4 + length;
    }
    return false;
}

/* ---- M4A ---- */

/* From `place` on, the box of this name; what is in it is between the two */
static bool find_box(const char *name, int32_t *place, int32_t *end)
{
    unsigned char box[8];

    while (*place + 8 <= *end && read_bytes(*place, box, 8)) {
        int32_t length = big_endian(box, 4);

        if (length < 8 || length > *end - *place)
            return false;
        if (rb->memcmp(box + 4, name, 4) == 0) {
            *end = *place + length;
            *place += 8;
            return true;
        }
        *place += length;
    }
    return false;
}

static bool find_in_m4a(int32_t *offset, int32_t *size)
{
    static const struct { char name[5]; unsigned char skip; } boxes[] = {
        { "moov", 0 }, { "udta", 0 }, { "meta", 4 }, { "ilst", 0 },
        { "covr", 0 },
    };
    int32_t place = 0, end = rb->lseek(file, 0, SEEK_END);

    for (unsigned i = 0; i < ARRAYLEN(boxes); i++) {
        if (!find_box(boxes[i].name, &place, &end))
            return false;
        place += boxes[i].skip;
    }
    return find_jpeg(place, end - place, offset, size);
}

/* ---- */

static bool find_in_file(int32_t *offset, int32_t *size)
{
    unsigned char start[10];

    if (!read_bytes(0, start, sizeof(start)))
        return false;
    if (rb->memcmp(start, "ID3", 3) == 0)
        return find_in_id3(start, offset, size);
    if (rb->memcmp(start, "fLaC", 4) == 0)
        return find_in_flac(offset, size);
    if (rb->memcmp(start + 4, "ftyp", 4) == 0)
        return find_in_m4a(offset, size);
    return false;
}

bool tag_picture_find(const char *path, int32_t *offset, int32_t *size)
{
    file = rb->open(path, O_RDONLY);
    if (file < 0)
        return false;
    bool found = find_in_file(offset, size);
    rb->close(file);
    return found;
}

#endif
