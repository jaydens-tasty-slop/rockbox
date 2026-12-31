/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "line.h"
#include "lib/ui/ui_path.h"

#define TAB_COLUMNS 4

static bool is_space(char c)
{
    return c == ' ' || c == '\t';
}

static bool is_digit(char c)
{
    return c >= '0' && c <= '9';
}

/* ---- where the line ends ---- */

static void find_end(struct line *line, const char *text, int size)
{
    int i = line->start;

    while (i < size && text[i] != '\n' && text[i] != '\r')
        i++;
    line->end = i;
    if (i < size)
        i += text[i] == '\r' && i + 1 < size && text[i + 1] == '\n' ? 2 : 1;
    line->next = i;
}

static int skip_spaces(const char *text, int i, int end)
{
    while (i < end && is_space(text[i]))
        i++;
    return i;
}

/* ---- Markdown ---- */

/* After "-", "*", "+" or "12." and its space; -1: none is there */
static int after_bullet(const char *text, int i, int end)
{
    int digits = i;

    while (digits < end && is_digit(text[digits]))
        digits++;
    if (digits > i)
        i = digits < end && (text[digits] == '.' || text[digits] == ')')
            ? digits + 1 : end;
    else if (i < end && (text[i] == '-' || text[i] == '*' || text[i] == '+'))
        i++;
    else
        return -1;
    return i < end && is_space(text[i]) ? skip_spaces(text, i, end) : -1;
}

/* "[ ] " or "[x] " at i */
static bool is_box(const char *text, int i, int end)
{
    return i + 3 <= end && text[i] == '[' && text[i + 2] == ']' &&
           (text[i + 1] == ' ' || text[i + 1] == 'x' || text[i + 1] == 'X') &&
           (i + 3 == end || is_space(text[i + 3]));
}

static bool read_item(struct line *line, const char *text)
{
    int box = after_bullet(text, line->words, line->end);

    if (box < 0 || !is_box(text, box, line->end))
        return false;
    line->kind = LINE_ITEM;
    line->mark = box + 1;
    line->is_ticked = text[line->mark] != ' ';
    line->words = skip_spaces(text, box + 3, line->end);
    return true;
}

static bool read_heading(struct line *line, const char *text)
{
    const int most_signs = 6;
    int i = line->words;

    while (i < line->end && text[i] == '#')
        i++;
    if (i == line->words || i - line->words > most_signs ||
        (i < line->end && !is_space(text[i])))
        return false;
    line->kind = LINE_HEADING;
    line->words = skip_spaces(text, i, line->end);
    return true;
}

static int columns(const char *text, int from, int to)
{
    int count = 0;

    for (int i = from; i < to; i++)
        count += text[i] == '\t' ? TAB_COLUMNS : 1;
    return count;
}

static void read_markdown(struct line *line, const char *text)
{
    line->words = skip_spaces(text, line->start, line->end);
    line->indent = columns(text, line->start, line->words);
    if (line->words == line->end)
        line->kind = LINE_BLANK;
    else if (!read_item(line, text) && !read_heading(line, text))
        line->kind = LINE_TEXT;
}

/* ---- .shopper ---- */

static void read_shopper(struct line *line, const char *text)
{
    char first = line->start < line->end ? text[line->start] : '\0';

    line->words = line->start + 1;
    switch (first) {
    case '\0':
        line->kind = LINE_BLANK;
        line->words = line->start;
        break;
    case '#':
        line->kind = LINE_HEADING;
        break;
    case '$':
        line->kind = LINE_VIEW;
        break;
    case '!':
    case ' ':
        line->kind = LINE_ITEM;
        line->mark = line->start;
        line->is_ticked = first == ' ';
        break;
    default:
        line->kind = LINE_ITEM;
        line->is_ticked = true;
        line->words = line->start;
        break;
    }
}

/* ---- */

struct line line_at(const char *text, int size, int start,
                    enum note_format format)
{
    struct line line = { .start = start, .mark = -1 };

    find_end(&line, text, size);
    if (format == FORMAT_SHOPPER)
        read_shopper(&line, text);
    else
        read_markdown(&line, text);
    return line;
}

char line_mark(enum note_format format, bool is_ticked)
{
    if (format == FORMAT_SHOPPER)
        return is_ticked ? ' ' : '!';
    return is_ticked ? 'x' : ' ';
}

const char *line_prefix(enum note_format format, enum line_kind kind)
{
    bool is_shopper = format == FORMAT_SHOPPER;

    switch (kind) {
    case LINE_ITEM:
        return is_shopper ? "!" : "- [ ] ";
    case LINE_HEADING:
        return is_shopper ? "#" : "# ";
    default:
        return "";
    }
}

enum note_format format_of_path(const char *path)
{
    return path_ends_with(path, ".shopper") ? FORMAT_SHOPPER
                                            : FORMAT_MARKDOWN;
}
