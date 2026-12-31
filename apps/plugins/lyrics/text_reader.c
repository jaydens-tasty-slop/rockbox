/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <string.h>
#include "text_reader.h"
#include "lib/ui/ui_utf8.h"

#define NO_BYTE (-1)
#define REPLACEMENT_CHARACTER 0xFFFD

/* ---- UTF-8 ---- */

static bool is_valid_utf8(const char *text, int length)
{
    while (length > 0) {
        int size = ui_utf8_size(text, length);
        if (size == 0)
            return false;
        text += size;
        length -= size;
    }
    return true;
}

static int encode_utf8(uint32_t character, unsigned char bytes[4])
{
    int size = character < 0x80 ? 1 : character < 0x800 ? 2
             : character < 0x10000 ? 3 : 4;
    static const unsigned char first_byte[] = { 0, 0, 0xC0, 0xE0, 0xF0 };

    for (int i = size - 1; i > 0; i--) {
        bytes[i] = 0x80 | (character & 0x3F);
        character >>= 6;
    }
    bytes[0] = first_byte[size] | character;
    return size;
}

/* ---- bytes ---- */

static bool fill_chunk(struct text_reader *reader)
{
    int count = reader->input.read(reader->input.context, reader->chunk,
                                   sizeof(reader->chunk));

    reader->chunk_used = 0;
    reader->chunk_size = count > 0 ? count : 0;
    return count > 0;
}

static int file_byte(struct text_reader *reader)
{
    if (reader->chunk_used == reader->chunk_size && !fill_chunk(reader))
        return NO_BYTE;
    return reader->chunk[reader->chunk_used++];
}

/* A byte to be read again before the others */
static void put_back(struct text_reader *reader, unsigned char byte)
{
    memmove(reader->pending + 1, reader->pending,
            sizeof(reader->pending) - 1);
    reader->pending[0] = byte;
    reader->pending_count++;
}

/* ---- UTF-16, turned into UTF-8 on the way ---- */

static bool is_utf16(const struct text_reader *reader)
{
    return reader->encoding == TEXT_UTF16_LE ||
           reader->encoding == TEXT_UTF16_BE;
}

/* Two bytes, or NO_BYTE at the end */
static int32_t utf16_unit(struct text_reader *reader)
{
    int first = file_byte(reader), second = file_byte(reader);

    if (first == NO_BYTE || second == NO_BYTE)
        return NO_BYTE;
    return reader->encoding == TEXT_UTF16_LE ? second << 8 | first
                                             : first << 8 | second;
}

static int32_t utf16_character(struct text_reader *reader)
{
    int32_t unit = utf16_unit(reader), second;

    if (unit < 0xD800 || unit > 0xDFFF)
        return unit;
    if (unit > 0xDBFF)
        return REPLACEMENT_CHARACTER;       /* the second half of a pair */
    second = utf16_unit(reader);
    if (second < 0xDC00 || second > 0xDFFF)
        return second == NO_BYTE ? NO_BYTE : REPLACEMENT_CHARACTER;
    return 0x10000 + ((unit - 0xD800) << 10) + (second - 0xDC00);
}

/* The next byte of the text, UTF-16 as UTF-8 */
static int next_byte(struct text_reader *reader)
{
    if (reader->pending_count == 0) {
        if (!is_utf16(reader))
            return file_byte(reader);
        int32_t character = utf16_character(reader);
        if (character == NO_BYTE)
            return NO_BYTE;
        reader->pending_count = encode_utf8(character, reader->pending);
    }
    int byte = reader->pending[0];
    memmove(reader->pending, reader->pending + 1,
            sizeof(reader->pending) - 1);
    reader->pending_count--;
    return byte;
}

/* ---- lines ---- */

static void read_byte_order_mark(struct text_reader *reader)
{
    const unsigned char *start = reader->chunk;

    if (!fill_chunk(reader))
        return;
    if (reader->chunk_size >= 3 && !memcmp(start, "\xEF\xBB\xBF", 3)) {
        reader->encoding = TEXT_UTF8;
        reader->chunk_used = 3;
    } else if (reader->chunk_size >= 2 && !memcmp(start, "\xFF\xFE", 2)) {
        reader->encoding = TEXT_UTF16_LE;
        reader->chunk_used = 2;
    } else if (reader->chunk_size >= 2 && !memcmp(start, "\xFE\xFF", 2)) {
        reader->encoding = TEXT_UTF16_BE;
        reader->chunk_used = 2;
    } else if (is_utf16(reader) && reader->chunk_size >= 2 &&
               !start[0] != !start[1])
        /* a Latin letter's 0 is its high byte */
        reader->encoding = start[1] ? TEXT_UTF16_BE : TEXT_UTF16_LE;
}

void text_reader_open(struct text_reader *reader, struct text_input input,
                      enum text_encoding encoding, text_decoder *decoder)
{
    memset(reader, 0, sizeof(*reader));
    reader->input = input;
    reader->encoding = encoding;
    reader->decoder = decoder;
    read_byte_order_mark(reader);
}

static void end_line(struct text_reader *reader, int byte)
{
    int length = 0;

    if (byte != NO_BYTE)
        reader->ending[length++] = byte;
    if (byte == '\r') {
        int next = next_byte(reader);
        if (next == '\n')
            reader->ending[length++] = next;
        else if (next != NO_BYTE)
            put_back(reader, next);
    }
    reader->ending[length] = '\0';
}

/* A line that is too long is cut between characters where that can be */
static bool must_cut(const struct text_reader *reader, int byte)
{
    return reader->length == TEXT_LINE_MAX ||
           (reader->length > TEXT_LINE_MAX - 4 && (byte & 0xC0) != 0x80);
}

static void judge_encoding(struct text_reader *reader)
{
    reader->line_is_utf8 = reader->encoding != TEXT_CODEPAGE &&
                           (reader->encoding != TEXT_UNMARKED ||
                            is_valid_utf8(reader->line, reader->length));
}

bool text_reader_next(struct text_reader *reader)
{
    bool was_cut = reader->length > 0 && !reader->ending[0];
    int byte;

    reader->length = 0;
    reader->ending[0] = '\0';
    reader->is_continued = was_cut;
    while ((byte = next_byte(reader)) != NO_BYTE && byte != '\n' &&
           byte != '\r') {
        if (must_cut(reader, byte)) {
            put_back(reader, byte);
            break;
        }
        reader->line[reader->length++] = byte;
    }
    if (byte == NO_BYTE || byte == '\n' || byte == '\r')
        end_line(reader, byte);
    judge_encoding(reader);
    return byte != NO_BYTE || reader->length > 0;
}

bool text_reader_next_string(struct text_reader *reader)
{
    int byte;

    reader->length = 0;
    while ((byte = next_byte(reader)) != NO_BYTE && byte != 0)
        if (reader->length < TEXT_LINE_MAX)
            reader->line[reader->length++] = byte;
    judge_encoding(reader);
    return byte != NO_BYTE;
}

bool text_reader_bytes(struct text_reader *reader, unsigned char *bytes,
                       int size)
{
    for (int i = 0; i < size; i++) {
        int byte = file_byte(reader);
        if (byte == NO_BYTE)
            return false;
        bytes[i] = byte;
    }
    return true;
}

/* ---- text for the screen ---- */

/* It may stand before each text of a tag */
static bool is_byte_order_mark(const char *text, int size)
{
    return size == 3 && !memcmp(text, "\xEF\xBB\xBF", 3);
}

/* In place; a tab or a line end becomes a space */
static int clean(char *text, int length)
{
    int kept = 0;

    for (int i = 0; i < length; ) {
        int size = ui_utf8_size(text + i, length - i);
        unsigned char first = text[i];

        if (first == '\t' || first == '\n')
            text[kept++] = ' ';
        else if (size > 0 && first >= ' ' && first != 0x7F &&
                 !is_byte_order_mark(text + i, size)) {
            memmove(text + kept, text + i, size);
            kept += size;
        }
        i += size > 0 ? size : 1;
    }
    return kept;
}

int text_reader_decode(const struct text_reader *reader, const char *part,
                       int length, char *utf8, int size)
{
    if (reader->line_is_utf8) {
        length = length < size ? length : size;
        memcpy(utf8, part, length);
    } else
        length = reader->decoder(part, length, utf8, size);
    return clean(utf8, length);
}
