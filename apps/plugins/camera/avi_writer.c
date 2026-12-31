/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "avi_writer.h"
#include "avi_format.h"
#include "avi_repair.h"

/* An entry of the index while it grows: the size, and what it is. Where a
 * chunk is follows from the sizes before it. */
#define ENTRY_IS_SOUND 0x80000000u
#define ENTRY_IS_OTHER 0x40000000u      /* no line of the index */
#define ENTRY_SIZE     0x3fffffffu

#define PART_BYTES (AVI_PART_ENTRIES * sizeof(uint32_t))

static void append_words(struct avi_writer *writer, const uint32_t *words,
                         int count)
{
    uint8_t bytes[AVI_INDEX_LINE];

    for (int i = 0; i < count; i++)
        avi_put_word(bytes + 4 * i, words[i]);
    block_file_append(&writer->file, bytes, 4 * count);
}

static void append_padding(struct avi_writer *writer, uint32_t size)
{
    static const uint8_t padding = 0;

    if (size & 1)
        block_file_append(&writer->file, &padding, 1);
}

static void append_chunk(struct avi_writer *writer, uint32_t id,
                         const void *bytes, uint32_t size)
{
    append_words(writer, (const uint32_t[]){ id, size }, 2);
    block_file_append(&writer->file, bytes, size);
    append_padding(writer, size);
}

/* ---- the index ---- */

/* A full part goes into the file, among the pictures. It is only for
 * finish(), so it is in the player's own byte order. */
static void store_full_part(struct avi_writer *writer)
{
    if (writer->entry_count < AVI_PART_ENTRIES)
        return;
    writer->index->places[writer->part_count++] =
        block_file_position(&writer->file) + AVI_CHUNK_HEADER;
    append_chunk(writer, AVI_OTHER, writer->index->entries, PART_BYTES);
    writer->entry_count = 0;
}

static uint32_t index_lines(const struct avi_writer *writer)
{
    return (uint32_t)writer->part_count * AVI_PART_ENTRIES +
           writer->entry_count - writer->skipped;
}

void avi_append_index_header(struct avi_writer *writer, uint32_t lines)
{
    append_words(writer, (const uint32_t[]){
                             AVI_ID("idx1"), lines * AVI_INDEX_LINE }, 2);
}

void avi_append_index_line(struct avi_writer *writer, uint32_t id,
                           uint32_t offset, uint32_t size)
{
    enum { WHOLE_PICTURE = 0x10 };      /* a player can start at it */

    append_words(writer, (const uint32_t[]){
                             id, size ? WHOLE_PICTURE : 0, offset, size }, 4);
}

/* *offset: of the first entry's chunk; it moves on behind the last one's */
static void append_entries(struct avi_writer *writer, const uint32_t *entries,
                           int count, uint32_t *offset)
{
    for (int i = 0; i < count; i++) {
        uint32_t size = entries[i] & ENTRY_SIZE;

        if (!(entries[i] & ENTRY_IS_OTHER))
            avi_append_index_line(writer, entries[i] & ENTRY_IS_SOUND
                                          ? AVI_SOUND : AVI_PICTURE,
                                  *offset, size);
        *offset += avi_chunk_bytes(size);
    }
}

static bool append_stored_part(struct avi_writer *writer, int file,
                               uint32_t place, uint32_t *offset)
{
    uint32_t entries[64];

    if (rb->lseek(file, place, SEEK_SET) != (off_t)place)
        return false;
    for (int i = 0; i < AVI_PART_ENTRIES; i += ARRAYLEN(entries)) {
        if (rb->read(file, entries, sizeof(entries)) !=
            (ssize_t)sizeof(entries))
            return false;
        append_entries(writer, entries, ARRAYLEN(entries), offset);
    }
    *offset += avi_chunk_bytes(PART_BYTES);
    return true;
}

static void append_index(struct avi_writer *writer)
{
    uint32_t offset = AVI_INDEX_START;
    int file = -1;

    avi_append_index_header(writer, index_lines(writer));
    /* a second handle: going back and forth in a long file is slow */
    if (writer->part_count)
        file = rb->open(writer->file.path, O_RDONLY);
    for (int i = 0; i < writer->part_count && !writer->file.failed; i++)
        if (!append_stored_part(writer, file, writer->index->places[i],
                                &offset))
            writer->file.failed = true;
    if (file >= 0)
        rb->close(file);
    append_entries(writer, writer->index->entries, writer->entry_count,
                   &offset);
    block_file_flush(&writer->file);
}

/* ---- from begin to finish ---- */

bool avi_begin(struct avi_writer *writer, const char *path,
               const struct avi_format *format,
               const struct avi_memory *memory)
{
    static uint8_t header[AVI_HEADER_SIZE];

    memset(writer, 0, sizeof(*writer));
    writer->format = *format;
    writer->index = memory->index;
    if (!block_file_create(&writer->file, path, memory->buffer, memory->size))
        return false;
    avi_make_header(header, writer, 0, 0);
    block_file_append(&writer->file, header, sizeof(header));
    return !writer->file.failed;
}

static bool has_room(const struct avi_writer *writer, uint32_t size)
{
    return !writer->file.failed && writer->part_count < AVI_MOST_PARTS &&
           avi_size(writer) + avi_chunk_bytes(PART_BYTES) +
           avi_chunk_bytes(size) <= AVI_MOST_BYTES;
}

static bool add_entry(struct avi_writer *writer, uint32_t entry)
{
    if (writer->file.failed)
        return false;
    writer->index->entries[writer->entry_count++] = entry;
    return true;
}

bool avi_begin_picture(struct avi_writer *writer)
{
    if (!has_room(writer, 0))
        return false;
    store_full_part(writer);
    writer->picture_start = block_file_position(&writer->file);
    block_file_hold(&writer->file);
    append_words(writer, (const uint32_t[]){ AVI_PICTURE, 0 }, 2);
    return !writer->file.failed;
}

static uint32_t picture_size(const struct avi_writer *writer)
{
    return block_file_position(&writer->file) - writer->picture_start -
           AVI_CHUNK_HEADER;
}

bool avi_add_bytes(struct avi_writer *writer, const void *bytes, size_t count)
{
    if (picture_size(writer) + count > AVI_MOST_PICTURE)
        return false;
    block_file_append(&writer->file, bytes, count);
    return !writer->file.failed;
}

bool avi_end_picture(struct avi_writer *writer, bool keep)
{
    uint32_t size = picture_size(writer);
    uint8_t header[AVI_CHUNK_HEADER];

    if (!keep && block_file_rewind(&writer->file, writer->picture_start)) {
        block_file_release(&writer->file);
        return true;
    }
    avi_put_word(header, keep ? AVI_PICTURE : AVI_OTHER);
    avi_put_word(header + 4, size);
    append_padding(writer, size);
    block_file_patch(&writer->file, writer->picture_start, header,
                     sizeof(header));
    block_file_release(&writer->file);
    if (!add_entry(writer, keep ? size : size | ENTRY_IS_OTHER))
        return false;
    if (keep)
        writer->pictures++;
    else
        writer->skipped++;
    return true;
}

bool avi_add_missing_picture(struct avi_writer *writer)
{
    return avi_begin_picture(writer) && avi_end_picture(writer, true);
}

bool avi_add_sound(struct avi_writer *writer, const int16_t *samples,
                   int count)
{
    uint32_t size = count * sizeof(*samples);

    if (!has_room(writer, size))
        return false;
    store_full_part(writer);
    append_chunk(writer, AVI_SOUND, samples, size);
    if (!add_entry(writer, size | ENTRY_IS_SOUND))
        return false;
    writer->samples += count;
    return true;
}

uint32_t avi_size(const struct avi_writer *writer)
{
    /* with one more line for what is about to come */
    return block_file_position(&writer->file) + AVI_CHUNK_HEADER +
           (index_lines(writer) + 1) * AVI_INDEX_LINE;
}

enum avi_result avi_complete(struct avi_writer *writer, uint32_t movie_end)
{
    static uint8_t header[AVI_HEADER_SIZE];
    struct block_file *file = &writer->file;
    bool indexed = !file->failed;

    if (!indexed) {
        /* a player finds everything without it */
        rb->ftruncate(file->file, movie_end);
        file->written = movie_end;
        file->failed = false;
    }
    avi_make_header(header, writer, movie_end, file->written);
    block_file_patch(file, 0, header, sizeof(header));
    if (!block_file_close(file))
        return AVI_FAILED;
    return indexed ? AVI_DONE : AVI_NOT_INDEXED;
}

enum avi_result avi_finish(struct avi_writer *writer)
{
    struct block_file *file = &writer->file;
    uint32_t movie_end;

    if (file->file < 0)
        return AVI_FAILED;
    block_file_flush(file);
    if (file->failed) {
        /* the last block is there in part: see what is whole */
        const struct avi_memory memory = {
            file->buffer, 2 * file->block_size, writer->index
        };
        block_file_close(file);
        return avi_repair_all(file->path, &memory);
    }
    if (!writer->pictures) {
        block_file_close(file);
        return AVI_EMPTY;
    }
    movie_end = file->written;
    append_index(writer);
    return avi_complete(writer, movie_end);
}
