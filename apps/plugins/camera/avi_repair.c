/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The file is walked twice, from chunk to chunk: once to find its end and
 * count, once to write the index. */
#include "avi_repair.h"
#include "avi_format.h"

#define CHUNKS_PER_STEP 32

struct chunk { uint32_t id, size; };

static bool read_at(int file, uint32_t place, void *bytes, size_t count)
{
    return rb->lseek(file, place, SEEK_SET) == (off_t)place &&
           rb->read(file, bytes, count) == (ssize_t)count;
}

static bool read_our_header(int file, struct avi_format *format,
                            uint32_t *pictures)
{
    static uint8_t header[AVI_HEADER_SIZE];

    return read_at(file, 0, header, sizeof(header)) &&
           avi_read_header(header, format, pictures);
}

bool avi_read_info(const char *path, struct avi_format *format,
                   uint32_t *pictures)
{
    int file = rb->open(path, O_RDONLY);
    bool ours;

    if (file < 0)
        return false;
    ours = read_our_header(file, format, pictures);
    rb->close(file);
    return ours;
}

bool avi_repair_begin(struct avi_repair *repair, const char *path,
                      const struct avi_memory *memory)
{
    uint32_t pictures;

    memset(repair, 0, sizeof(*repair));
    repair->memory = *memory;
    repair->position = AVI_HEADER_SIZE;
    rb->strlcpy(repair->writer.file.path, path,
                sizeof(repair->writer.file.path));
    repair->writer.file.file = -1;
    repair->file = rb->open(path, O_RDONLY);
    if (repair->file < 0)
        return false;
    repair->file_size = rb->lseek(repair->file, 0, SEEK_END);
    if (read_our_header(repair->file, &repair->writer.format, &pictures))
        return true;
    rb->close(repair->file);
    return false;
}

/* The chunk at the present position; false: no whole one of ours is there */
static bool read_chunk(const struct avi_repair *repair, struct chunk *chunk)
{
    uint8_t bytes[AVI_CHUNK_HEADER];
    uint32_t left = repair->file_size - repair->position;

    if (left < sizeof(bytes) ||
        !read_at(repair->file, repair->position, bytes, sizeof(bytes)))
        return false;
    chunk->id = avi_read_word(bytes);
    chunk->size = avi_read_word(bytes + 4);
    return (chunk->id == AVI_PICTURE || chunk->id == AVI_SOUND ||
            chunk->id == AVI_OTHER) &&
           chunk->size < left && avi_chunk_bytes(chunk->size) <= left;
}

static void count_chunk(struct avi_repair *repair, const struct chunk *chunk)
{
    if (chunk->id == AVI_OTHER)
        return;
    repair->lines++;
    if (chunk->id == AVI_PICTURE)
        repair->writer.pictures++;
    else
        repair->writer.samples += chunk->size / sizeof(int16_t);
}

static void index_chunk(struct avi_repair *repair, const struct chunk *chunk)
{
    uint32_t offset = repair->position - AVI_HEADER_SIZE + AVI_INDEX_START;

    if (chunk->id != AVI_OTHER)
        avi_append_index_line(&repair->writer, chunk->id, offset,
                              chunk->size);
}

/* The end is found: cut off the rest, and start with the index */
static bool begin_index(struct avi_repair *repair)
{
    struct block_file *file = &repair->writer.file;
    char path[MAX_PATH];

    repair->stage = REPAIR_INDEXES;
    repair->movie_end = repair->position;
    repair->position = AVI_HEADER_SIZE;
    rb->strlcpy(path, file->path, sizeof(path));
    if (!block_file_continue(file, path, repair->memory.buffer,
                             repair->memory.size, repair->movie_end))
        return false;
    avi_append_index_header(&repair->writer, repair->lines);
    return true;
}

void avi_repair_cancel(struct avi_repair *repair)
{
    rb->close(repair->file);
    block_file_close(&repair->writer.file);
}

/* At the end of a walk; true: it was the last */
static bool end_walk(struct avi_repair *repair, enum avi_result *result)
{
    if (repair->stage == REPAIR_LOOKS) {
        if (repair->writer.pictures && begin_index(repair))
            return false;
        *result = repair->writer.pictures ? AVI_FAILED : AVI_EMPTY;
        avi_repair_cancel(repair);
        return true;
    }
    block_file_flush(&repair->writer.file);
    rb->close(repair->file);
    *result = avi_complete(&repair->writer, repair->movie_end);
    return true;
}

bool avi_repair_step(struct avi_repair *repair, enum avi_result *result)
{
    bool looks = repair->stage == REPAIR_LOOKS;
    struct chunk chunk;

    for (int i = 0; i < CHUNKS_PER_STEP; i++) {
        if ((!looks && repair->position >= repair->movie_end) ||
            !read_chunk(repair, &chunk))
            return end_walk(repair, result);
        if (looks)
            count_chunk(repair, &chunk);
        else
            index_chunk(repair, &chunk);
        repair->position += avi_chunk_bytes(chunk.size);
    }
    return false;
}

int avi_repair_progress(const struct avi_repair *repair)
{
    int half = repair->position / (repair->file_size / 500 + 1);

    return repair->stage == REPAIR_LOOKS ? half : 500 + half;
}

enum avi_result avi_repair_all(const char *path,
                               const struct avi_memory *memory)
{
    static struct avi_repair repair;    /* a path is in it */
    enum avi_result result;

    if (!avi_repair_begin(&repair, path, memory))
        return AVI_FAILED;
    while (!avi_repair_step(&repair, &result))
        ;
    return result;
}
