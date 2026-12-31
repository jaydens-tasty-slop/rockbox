/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "block_file.h"

static bool start(struct block_file *file, const char *path, int flags,
                  uint8_t *buffer, size_t size)
{
    memset(file, 0, sizeof(*file));
    rb->strlcpy(file->path, path, sizeof(file->path));
    file->buffer = buffer;
    file->block_size = size / 2;
    file->file = rb->open(path, flags, 0666);
    file->failed = file->file < 0;
    return !file->failed;
}

bool block_file_create(struct block_file *file, const char *path,
                       uint8_t *buffer, size_t size)
{
    return start(file, path, O_WRONLY | O_CREAT | O_TRUNC, buffer, size);
}

bool block_file_continue(struct block_file *file, const char *path,
                         uint8_t *buffer, size_t size, uint32_t end)
{
    if (!start(file, path, O_WRONLY, buffer, size))
        return false;
    file->written = end;
    file->failed = rb->ftruncate(file->file, end) < 0 ||
                   rb->lseek(file->file, end, SEEK_SET) != (off_t)end;
    return !file->failed;
}

/* The first `count` bytes of the buffer go to the card */
static void write_out(struct block_file *file, size_t count)
{
    ssize_t done = rb->write(file->file, file->buffer, count);

    if (done != (ssize_t)count) {
        file->failed = true;
        file->written += MAX(done, 0);
        file->waiting = 0;
        return;
    }
    file->written += count;
    file->waiting -= count;
    memmove(file->buffer, file->buffer + count, file->waiting);
}

/* A whole block goes as soon as nothing in it can change any more */
static void write_full_blocks(struct block_file *file)
{
    size_t limit = file->held ? 2 * file->block_size : file->block_size;

    while (!file->failed && file->waiting >= limit)
        write_out(file, file->block_size);
}

void block_file_append(struct block_file *file, const void *bytes,
                       size_t count)
{
    const uint8_t *from = bytes;

    while (count > 0 && !file->failed) {
        size_t piece = MIN(count, 2 * file->block_size - file->waiting);

        memcpy(file->buffer + file->waiting, from, piece);
        file->waiting += piece;
        from += piece;
        count -= piece;
        write_full_blocks(file);
    }
}

void block_file_flush(struct block_file *file)
{
    if (!file->failed && file->waiting)
        write_out(file, file->waiting);
}

void block_file_hold(struct block_file *file)
{
    file->held = true;
}

void block_file_release(struct block_file *file)
{
    file->held = false;
    write_full_blocks(file);
}

/* `count` bytes that are on the card already */
static void patch_card(struct block_file *file, uint32_t position,
                       const void *bytes, size_t count)
{
    if (rb->lseek(file->file, position, SEEK_SET) != (off_t)position ||
        rb->write(file->file, bytes, count) != (ssize_t)count ||
        rb->lseek(file->file, file->written, SEEK_SET) !=
        (off_t)file->written)
        file->failed = true;
}

void block_file_patch(struct block_file *file, uint32_t position,
                      const void *bytes, size_t count)
{
    size_t on_card = position < file->written
                     ? MIN(count, file->written - position) : 0;

    if (file->failed)
        return;
    if (count > on_card)
        memcpy(file->buffer + (position + on_card - file->written),
               (const uint8_t *)bytes + on_card, count - on_card);
    if (on_card)
        patch_card(file, position, bytes, on_card);
}

bool block_file_rewind(struct block_file *file, uint32_t position)
{
    if (file->failed || position < file->written)
        return false;
    file->waiting = position - file->written;
    return true;
}

/* A file's size goes into its folder when a handle on it is closed. A second
 * handle does that without losing the first one's place, which would have to
 * be searched from the start of the file. */
void block_file_checkpoint(struct block_file *file)
{
    int second;

    if (file->failed || !file->written)
        return;
    second = rb->open(file->path, O_WRONLY);
    if (second >= 0)
        rb->close(second);
}

bool block_file_close(struct block_file *file)
{
    bool complete;

    if (file->file < 0)
        return false;
    block_file_flush(file);
    complete = rb->close(file->file) >= 0 && !file->failed;
    file->file = -1;
    return complete;
}
