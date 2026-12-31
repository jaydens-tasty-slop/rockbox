/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "plugin.h"
#include "bidi.h"
#include "ui_order.h"

#define LONGEST_LINE 200    /* bytes; a longer one stays as it is */

enum direction { NEUTRAL, FROM_LEFT, FROM_RIGHT };

/* With "=": "x =" stays a formula */
static bool is_letter_or_digit(ucschar_t c)
{
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
           (c >= 'a' && c <= 'z') || c == '=' || c >= 0x80;
}

static enum direction direction_of(ucschar_t c)
{
    return is_rtl_char(c) ? FROM_RIGHT
         : is_letter_or_digit(c) ? FROM_LEFT : NEUTRAL;
}

/* "-5", but not the dash in "a - 5" */
static bool is_sign_of_number(const char *text)
{
    return (*text == '-' || *text == '+') && text[1] >= '0' && text[1] <= '9';
}

/* The bytes of the part that `text` starts with: words of one direction with
 * what is between them, or one other character */
static int part_length(const char *text)
{
    const char *next = text, *end = text + 1;
    enum direction direction = is_sign_of_number(text) ? FROM_LEFT : NEUTRAL;
    int open_brackets = 0;

    while (*next) {
        ucschar_t c;
        const char *here = next;

        next = (const char *)rb->utf8decode((const unsigned char *)here, &c);
        enum direction other = direction_of(c);
        if (other == NEUTRAL && direction == NEUTRAL)
            break;
        if (other != NEUTRAL && direction == NEUTRAL)
            direction = other;
        if (c == '(' && direction == FROM_LEFT)
            open_brackets++;
        if (other == direction || (c == '%' && here == end))
            end = next;
        else if (c == ')' && here == end && open_brackets > 0) {
            open_brackets--;                    /* of "1/(2x)" */
            end = next;
        } else if (other != NEUTRAL)
            break;
    }
    return end - text;
}

static char turned_bracket(char c)
{
    return c == '(' ? ')' : c == ')' ? '(' : c;
}

static bool has_words_from_right(const char *line)
{
    while (*line) {
        ucschar_t c;

        line = (const char *)rb->utf8decode((const unsigned char *)line, &c);
        if (is_rtl_char(c))
            return true;
    }
    return false;
}

/* Rockbox's own Hebrew has the apostrophe of a short weekday where the core
 * draws it right if nothing else is in the line: before the letter. Here it
 * comes after it. */
static void move_apostrophes(char *line)
{
    char *start = line;

    for (; *line; line++) {
        bool in_word = line > start && line[-1] != ' ';
        ucschar_t c;

        rb->utf8decode((const unsigned char *)line + 1, &c);
        if (*line != '\'' || in_word || !is_rtl_char(c))
            continue;
        line[0] = line[1];                      /* a letter of two bytes */
        line[1] = line[2];
        line[2] = '\'';
    }
}

const bool ui_has_right_to_left = true;

const char *ui_order_from_right(const char *line)
{
    static char ordered[LONGEST_LINE];
    char copy[LONGEST_LINE];
    char *start = ordered + sizeof(ordered) - 1;

    if (rb->strlen(line) >= sizeof(ordered) || !has_words_from_right(line))
        return line;
    rb->strlcpy(copy, line, sizeof(copy));
    move_apostrophes(copy);
    line = copy;
    *start = '\0';
    while (*line) {
        int length = part_length(line);

        start -= length;
        rb->memcpy(start, line, length);
        if (length == 1)
            *start = turned_bracket(*start);
        line += length;
    }
    return start;
}
