/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "summary.h"
#include "encoding.h"
#include "note.h"
#include "lib/ui/ui_path.h"
#include "lib/ui/ui_utf8.h"

#define MOST_READ (128 * 1024)

struct reader {
    struct summary *summary;
    enum note_format format;
    char line[LINE_START];
    int length;
    bool is_first;              /* no line with words has come yet */
};

/* ---- texts ---- */

/* Old encodings in UTF-8 and only whole characters, cut to `size` */
static void copy_clean(char *to, int size, const char *from, int length)
{
    char converted[LINE_START * 3 + 1];
    int used = 0;

    if (encoding_of(from, length) == ENCODING_OLD) {
        char *end = (char *)rb->iso_decode((const unsigned char *)from,
                                           (unsigned char *)converted, 0,
                                           length);
        from = converted;
        length = end - converted;
    }
    while (used < length && used < size - 1) {
        to[used] = (unsigned char)from[used] < ' ' ? ' ' : from[used];
        used++;
    }
    if (used < length)
        used = ui_utf8_cut(from, used);
    to[used] = '\0';
}

static void add_to_preview(struct summary *summary, const char *words,
                           int length, const char *between)
{
    const int size = sizeof(summary->preview);
    int used = rb->strlen(summary->preview);

    if (length <= 0 || used + 6 > size)
        return;
    if (used) {
        rb->strlcat(summary->preview, between, size);
        used = rb->strlen(summary->preview);
    }
    copy_clean(summary->preview + used, size - used, words, length);
}

/* ---- lines ---- */

/* A long line was cut, perhaps within a character */
static void end_with_whole_character(struct reader *reader)
{
    const char *line = reader->line;

    while (reader->length > 0 && ui_utf8_is_inside(line + reader->length - 1))
        reader->length--;
    if (reader->length > 0 && (unsigned char)line[reader->length - 1] >= 0xc0)
        reader->length--;
}

static void take_line(struct reader *reader)
{
    if (reader->length == LINE_START)
        end_with_whole_character(reader);

    struct summary *summary = reader->summary;
    struct line line = line_at(reader->line, reader->length, 0,
                               reader->format);
    const char *words = reader->line + line.words;
    int length = line.end - line.words;
    bool is_first = reader->is_first;

    reader->length = 0;
    if (line.kind == LINE_BLANK || line.kind == LINE_VIEW)
        return;
    reader->is_first = false;
    if (line.kind == LINE_ITEM)
        ++*(line.is_ticked ? &summary->ticked : &summary->open);
    else if (is_first && reader->format == FORMAT_MARKDOWN && length > 0) {
        copy_clean(summary->title, sizeof(summary->title), words, length);
        return;
    }
    if (line.kind == LINE_ITEM && !line.is_ticked)
        add_to_preview(summary, words, length, ", ");
    else if (line.kind == LINE_TEXT)
        add_to_preview(summary, words, length, summary->open ? ". " : " ");
}

static void take_bytes(struct reader *reader, const char *bytes, int count)
{
    for (int i = 0; i < count; i++) {
        if (bytes[i] == '\n' || bytes[i] == '\r')
            take_line(reader);
        else if (reader->length < LINE_START)
            reader->line[reader->length++] = bytes[i];
    }
}

/* ---- */

bool summary_read(struct summary *summary, const char *path)
{
    struct reader reader;
    int file = rb->open(path, O_RDONLY), length, total = 0;

    memset(summary, 0, sizeof(*summary));
    path_title(summary->title, sizeof(summary->title), path);
    if (file < 0)
        return false;
    memset(&reader, 0, sizeof(reader));
    reader.summary = summary;
    reader.format = format_of_path(path);
    reader.is_first = true;

    while (total < MOST_READ &&
           (length = rb->read(file, card_buffer, sizeof(card_buffer))) > 0) {
        bool has_bom = total == 0 && length >= 3 &&
                       !rb->memcmp(card_buffer, "\xef\xbb\xbf", 3);
        int skipped = has_bom ? 3 : 0;
        take_bytes(&reader, card_buffer + skipped, length - skipped);
        total += length;
    }
    take_line(&reader);
    summary->is_cut = total >= MOST_READ;
    summary->is_empty = reader.is_first && !summary->is_cut;
    rb->close(file);
    return true;
}
