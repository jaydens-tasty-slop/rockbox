/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "text_file.h"

#define SECTOR          512
#define KEPT_BEHIND     64      /* bytes: looking back doesn't read again */

/* ---- The window ---- */

void text_open(struct text_file *text, text_read_function read,
                   void *context, uint32_t size)
{
    text->read = read;
    text->context = context;
    text->size = size;
    text->failed = false;
    text->window_start = text->window_length = 0;
}

static int read_window(struct text_file *text, uint32_t offset)
{
    uint32_t start = offset > KEPT_BEHIND ? offset - KEPT_BEHIND : 0;
    int length;

    if (offset >= text->size)
        return -1;
    start -= start % SECTOR;
    length = text->read(text->context, start, text->window, TEXT_WINDOW);
    text->window_start = start;
    text->window_length = length > 0 ? length : 0;
    if (offset - start >= text->window_length)
    {
        text->failed = true;
        return -1;
    }
    return text->window[offset - start];
}

int text_byte(struct text_file *text, uint32_t offset)
{
    uint32_t place = offset - text->window_start;

    return place < text->window_length ? text->window[place]
                                       : read_window(text, offset);
}

/* ---- What is there ---- */

static bool is_newline(int c)
{
    return c == '\n' || c == '\r';
}

static bool is_continuation(int c)
{
    return c >= 0x80 && c < 0xC0;
}

bool text_same(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

bool text_follows(struct text_file *text, uint32_t at, const char *string)
{
    for (; *string; string++, at++)
        if (text_byte(text, at) != (uint8_t)*string)
            return false;
    return true;
}

uint32_t text_first(struct text_file *text)
{
    return text_follows(text, 0, "\xEF\xBB\xBF") ? 3 : 0;
}

bool text_is_line_start(struct text_file *text, uint32_t at)
{
    return at == text_first(text)
           || (at > 0 && is_newline(text_byte(text, at - 1)));
}

/* ---- An index ---- */

void text_index_start(struct text_index *index, uint32_t *starts, int room)
{
    *index = (struct text_index) { .starts = starts, .room = room };
}

void text_index_add(struct text_index *index, uint32_t start)
{
    if (index->count == index->room)
        index->is_full = index->is_done = true;
    else
        index->starts[index->count++] = start;
}

/* ---- Text for people ---- */

void text_writer_start(struct text_writer *writer, char *out, int size)
{
    *writer = (struct text_writer) { .out = out, .size = size };
    if (out)
        out[0] = '\0';
}

/* What goes before the next character: nothing at the very start */
static int gap_length(const struct text_writer *writer)
{
    if (!writer->has_text)
        return 0;
    return writer->lines_wait ? writer->lines_wait
                              : writer->space_waits ? 1 : 0;
}

static void append(struct text_writer *writer, const char *character,
                   int length)
{
    int gap = gap_length(writer);
    char between = writer->lines_wait ? '\n' : ' ';

    writer->has_text = true;
    writer->space_waits = false;
    writer->lines_wait = 0;
    if (!writer->out || writer->is_cut)
        return;
    if (writer->length + gap + length >= writer->size)
    {
        writer->is_cut = true;
        return;
    }
    for (int i = 0; i < gap; i++)
        writer->out[writer->length++] = between;
    for (int i = 0; i < length; i++)
        writer->out[writer->length++] = character[i];
    writer->out[writer->length] = '\0';
}

void text_write_string(struct text_writer *writer, const char *string)
{
    for (; *string; string++)
        if (*string == ' ')
            writer->space_waits = true;
        else
            append(writer, string, 1);
}

/* How many bytes the UTF-8 character here has; 0 if it isn't one */
static int utf8_length(struct text_file *text, uint32_t at)
{
    int c = text_byte(text, at), next = text_byte(text, at + 1);
    int length = c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3
                 : c >= 0xF0 && c < 0xF5 ? 4 : 0;

    for (int i = 1; i < length; i++)
        if (!is_continuation(text_byte(text, at + i)))
            return 0;
    /* too long a form, a surrogate, or past the last character */
    if ((c == 0xE0 && next < 0xA0) || (c == 0xED && next >= 0xA0)
        || (c == 0xF0 && next < 0x90) || (c == 0xF4 && next >= 0x90))
        return 0;
    return length;
}

/* Latin-1, and Windows' letters and quotes in the gap it leaves */
static void append_latin1(struct text_writer *writer, int c)
{
    static const struct { uint8_t from; char to[3]; } windows[] = {
        { 0x8A, "\xC5\xA0" }, { 0x8E, "\xC5\xBD" }, { 0x9A, "\xC5\xA1" },
        { 0x9E, "\xC5\xBE" }, { 0x91, "'" }, { 0x92, "'" }, { 0x93, "\"" },
        { 0x94, "\"" }, { 0x96, "-" }, { 0x97, "-" },
    };
    char letter[2] = { 0xC0 | c >> 6, 0x80 | (c & 0x3F) };

    if (c >= 0xA0)
    {
        append(writer, letter, 2);
        return;
    }
    for (unsigned i = 0; i < sizeof(windows) / sizeof(windows[0]); i++)
        if (windows[i].from == c)
            append(writer, windows[i].to, windows[i].to[1] ? 2 : 1);
}

/* Returns the bytes used */
static int write_character(struct text_writer *writer, struct text_file *text,
                           uint32_t at)
{
    int c = text_byte(text, at), length;
    char bytes[4];

    if (c >= 0 && (c <= ' ' || c == 0x7F))
    {
        /* one empty line is enough */
        if (writer->keeps_lines && writer->lines_wait < 2
            && (c == '\n' || (c == '\r' && text_byte(text, at + 1) != '\n')))
            writer->lines_wait++;
        writer->space_waits = true;
        return 1;
    }
    if (c < 0x80)
    {
        bytes[0] = c;
        append(writer, bytes, 1);
        return 1;
    }
    length = utf8_length(text, at);
    if (length == 0)
    {
        append_latin1(writer, c);
        return 1;
    }
    for (int i = 0; i < length; i++)
        bytes[i] = text_byte(text, at + i);
    append(writer, bytes, length);
    return length;
}

/* How many bytes to pass over before the character that is meant */
static int escape_length(struct text_file *text, uint32_t at,
                         enum text_style style)
{
    int next, second;

    if (style == TEXT_PGN_COMMENT || text_byte(text, at) != '\\')
        return 0;
    next = text_byte(text, at + 1);
    if (style == TEXT_PGN_TAG)
        return next == '"' || next == '\\' ? 1 : 0;
    second = text_byte(text, at + 2);
    if (!is_newline(next))
        return 1;
    return is_newline(second) && second != next ? 3 : 2;
}

void text_write_piece(struct text_writer *writer, struct text_file *text,
                      uint32_t start, int length, enum text_style style)
{
    uint32_t at = start;

    while (at - start < (uint32_t)length)
    {
        int c = text_byte(text, at), escape;

        if (c < 0)
            return;
        if (writer->in_command)
        {
            writer->in_command = c != ']';
            at++;
            continue;
        }
        if (style == TEXT_PGN_COMMENT && c == '[' && text_byte(text, at + 1) == '%')
        {
            writer->in_command = true;
            continue;
        }
        escape = escape_length(text, at, style);
        at += escape;
        if (escape < 2)
            at += write_character(writer, text, at);
    }
}
