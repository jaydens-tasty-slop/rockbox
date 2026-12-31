/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <assert.h>
#include <string.h>
#include "support.h"
#include "lib/ui/ui_utf8.h"

static int read_memory(void *context, void *buffer, int size)
{
    struct memory_file *file = context;
    int left = file->size - file->position;

    if (file->largest_read && size > file->largest_read)
        size = file->largest_read;
    size = size < left ? size : left;
    if (size > 0)
        memcpy(buffer, file->bytes + file->position, size);
    file->position += size;
    return size;
}

static bool skip_memory(void *context, int32_t bytes)
{
    struct memory_file *file = context;

    if (bytes < 0 || bytes > file->size - file->position)
        return false;
    file->position += bytes;
    return true;
}

struct text_input memory_input(struct memory_file *file)
{
    return (struct text_input){ read_memory, file };
}

struct tag_file memory_tag_file(struct memory_file *file)
{
    return (struct tag_file){ memory_input(file), skip_memory };
}

static bool write_memory(void *context, const void *bytes, int size)
{
    struct memory_output *output = context;

    if (size > output->room - output->size)
        return false;
    memcpy(output->bytes + output->size, bytes, size);
    output->size += size;
    return true;
}

struct text_output memory_output(struct memory_output *output)
{
    return (struct text_output){ write_memory, output };
}

int decode_latin1(const char *bytes, int length, char *utf8, int size)
{
    int written = 0;

    for (int i = 0; i < length && written + 2 <= size; i++) {
        unsigned char byte = bytes[i];
        if (byte < 0x80)
            utf8[written++] = byte;
        else {
            utf8[written++] = 0xC0 | byte >> 6;
            utf8[written++] = 0x80 | (byte & 0x3F);
        }
    }
    return written;
}

static void check_text(const char *text, int length)
{
    assert(text[length] == '\0' && (int)strlen(text) == length);
    for (int i = 0; i < length; ) {
        int size = ui_utf8_size(text + i, length - i);
        assert(size > 0);
        i += size;
    }
}

static void check_line(const struct lyrics *lyrics, int index)
{
    const struct lyric_line *line = &lyrics->lines[index];
    int length = line->length;

    if (line->kind == LINE_BREAK && line->stamp == NO_STAMP)
        return;
    assert(line->text + length < lyrics->used);
    check_text(lyrics_text(lyrics, line), length);
    for (int i = 0; i < line->word_count; i++) {
        const struct lyric_word *word = &lyrics_words(lyrics, line)[i];
        assert(word->start <= length);
        assert(i == 0 || word->start >= word[-1].start);
        lyrics_word_end(lyrics, index, i);
    }
}

void check_lyrics(const struct lyrics *lyrics)
{
    assert(lyrics->used <= (char *)lyrics->lines - lyrics->memory);
    assert((char *)(lyrics->lines + lyrics->count) ==
           lyrics->memory + lyrics->size);
    for (int i = 0; i < lyrics->count; i++) {
        check_line(lyrics, i);
        if (lyrics->is_timed && i > 0)
            assert(lyrics->lines[i].time >= lyrics->lines[i - 1].time);
        int on = lyrics_line_at(lyrics, lyrics->lines[i].time);
        assert(on >= -1 && on < lyrics->count);
        assert(lyrics_next_sung(lyrics, i, 1) < lyrics->count);
        assert(lyrics_following(lyrics, i) <= lyrics->count);
    }
    if (lyrics->title != NO_TEXT)
        check_text(lyrics->memory + lyrics->title,
                   strlen(lyrics->memory + lyrics->title));
}
