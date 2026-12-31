/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "wrap.h"

/* Measuring is most of the work of opening a note, and most of the text of
 * most notes is ASCII */
static uint8_t ascii_widths[128];
static struct font *font;

void wrap_load_font(void)
{
    font = rb->font_get(FONT_UI);
    for (int c = 0; c < 128; c++)
        ascii_widths[c] = rb->font_get_width(font, MAX(c, ' '));
}

/* The width of the character at `text`, and its bytes in *size */
static int measure(const char *text, int left, int *size)
{
    char character[8] = "";
    ucschar_t code;

    *size = 1;
    if ((unsigned char)text[0] < 0x80)
        return ascii_widths[(int)text[0]];
    memcpy(character, text, MIN(left, 6));
    *size = MIN((const char *)rb->utf8decode((unsigned char *)character,
                                             &code) - character, left);
    return rb->font_get_width(font, code);
}

int wrap_length(const char *text, int length, int width)
{
    int used = 0, size, after_space = 0;

    for (int i = 0; i < length; i += size) {
        used += measure(text + i, length - i, &size);
        if (text[i] == ' ')
            after_space = i;            /* a space may stand out */
        else if (used > width || i + size >= SCREEN_LINE)
            return after_space ? after_space : MAX(i, size);
    }
    return length;
}

int wrap_skip_spaces(const char *text, int length, int i)
{
    while (i < length && text[i] == ' ')
        i++;
    return i;
}

int wrap_count(const char *text, int length, int width)
{
    int count = 0, i = 0;

    do {
        i += wrap_length(text + i, length - i, width);
        i = wrap_skip_spaces(text, length, i);
        count++;
    } while (i < length);
    return count;
}
