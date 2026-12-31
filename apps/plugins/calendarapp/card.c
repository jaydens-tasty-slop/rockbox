/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "card.h"

char copy_buffer[COPY_SIZE];

/* Copy `size` bytes from where `from` stands */
static bool copy(int from, uint32_t size)
{
    while (size > 0) {
        int part = MIN(size, (uint32_t)COPY_SIZE);

        if (rb->read(from, copy_buffer, part) != part ||
            !ui_file_write(copy_buffer, part))
            return false;
        size -= part;
    }
    return true;
}

/* The changed file, from the old one */
static bool write_changed(int from, uint32_t offset, uint32_t size,
                          const char *text, int length)
{
    uint32_t old_size = rb->ffilesize(from);
    uint32_t end = offset + size;

    if (end < offset || end > old_size)
        return false;
    if (offset && !copy(from, offset))
        return false;
    if (!ui_file_write(text, length))
        return false;
    if (end == old_size)
        return true;
    return rb->lseek(from, end, SEEK_SET) == (off_t)end &&
           copy(from, old_size - end);
}

enum ui_file_result card_replace(const char *path, uint32_t offset,
                                 uint32_t size, const char *text, int length)
{
    bool is_written = false;
    int from;

    if (!ui_file_begin(path))           /* makes one if there is none */
        return ui_file_is_half_saved(path) ? UI_FILE_HALF_SAVED
                                           : UI_FILE_NOT_SAVED;
    from = rb->open(path, O_RDONLY);
    if (from >= 0) {
        is_written = write_changed(from, offset, size, text, length);
        rb->close(from);
    }
    return ui_file_finish(is_written);
}

uint32_t card_file_size(const char *path, char *last_byte)
{
    int file = rb->open(path, O_RDONLY);
    uint32_t size = 0;

    if (file < 0)
        return 0;
    size = rb->ffilesize(file);
    if (size == 0 || rb->lseek(file, size - 1, SEEK_SET) < 0 ||
        rb->read(file, last_byte, 1) != 1)
        *last_byte = '\n';
    rb->close(file);
    return size;
}
