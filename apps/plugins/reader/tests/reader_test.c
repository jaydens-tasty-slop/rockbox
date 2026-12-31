/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 The Rockbox YP3 port
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/
/* Runs the reader's engine on a PC. Used by run.py.
 *   reader_test dump BOOK DIR           title, contents and each chapter's flat file
 *   reader_test pages FLAT W H JUSTIFY  checks paging in both directions
 *   reader_test text FILE FLAT [ENCODING LINES [CODEPAGE]]  turns plain text into flat text
 *   reader_test words FLAT              the words one by one, then sentences backward
 *   reader_test links FLAT W H          each page's links, and finds them by their position
 *   reader_test picture BOOK FOLDER HASH  unpacks the picture with this path's hash
 *   reader_test trail                   where the reader's place is after following links
 *   reader_test survive BOOK DIR        only has to end without a memory error */
#include <iconv.h>
#include <stdlib.h>
#include <sys/stat.h>
#include "font_name.h"
#include "epub.h"
#include "links.h"
#include "plain_text.h"
#include "trail.h"
#include "words.h"

static struct epub_work work;
static struct layout layout;

/* As iso_decode() in the core. */
char *io_decode(int codepage, const uint8_t *from, char *to, int count)
{
    static const char *const names[] = {
        "ISO-8859-1", "ISO-8859-7", "ISO-8859-8", "CP1251", "ISO-8859-11", "CP1256", "ISO-8859-9",
        "ISO-8859-2", "CP1250", "CP1252", "CP932", "CP936", "CP949", "CP950" };
    iconv_t converter = iconv_open("UTF-8", names[codepage]);
    char *input = (char *)from;
    size_t left = count, room = count * 3;

    while (left && iconv(converter, &input, &left, &to, &room) == (size_t)-1)
        *to++ = '?', room--, input++, left--;
    iconv_close(converter);
    return to;
}

static int letter_size = 1;         /* of the test font, 1 to 3 */

static int test_width(void *context, uint32_t character, int style)
{
    (void)context;
    int width = character >= 0x2e80 ? 12 : strchr("il.,' ", (char)character) ? 3 : 6;
    return width * letter_size + (style & FLAT_BOLD ? 1 : 0) + (style & LAYOUT_HEADING ? 3 : 0);
}

static int test_height(void *context, int style)
{
    (void)context;
    return (style & LAYOUT_HEADING ? 18 : 12) * letter_size;
}

/* As a font without dashes and dots. */
static const char *test_stand_in(void *context, uint32_t character, int style)
{
    (void)context;
    (void)style;
    return character == 0x2014 ? "--" : character == 0x2026 ? "..." : NULL;
}

static int fail(const char *what, uint32_t offset)
{
    printf("FAIL %s at %u\n", what, offset);
    return 1;
}

static uint32_t stamp_of(const char *path)
{
    struct stat facts = { 0 };
    stat(path, &facts);
    return facts.st_size ^ facts.st_mtim.tv_nsec ^ facts.st_mtim.tv_sec << 16;
}

static int dump(const char *book, const char *folder, bool quiet)
{
    char index[512], scratch[512], flat[512];
    struct epub epub;
    struct epub_contents contents;

    snprintf(index, sizeof(index), "%s/index", folder);
    snprintf(scratch, sizeof(scratch), "%s/scratch", folder);
    for (int pass = 0; pass < 2; pass++)            /* the second uses the index */
    {
        int result = epub_open(&epub, book, stamp_of(book), index, scratch, &work);
        if (result != EPUB_OK)
        {
            printf("result %d\n", result);
            return 0;
        }
        if (!pass)
            epub_close(&epub);
    }
    if (!quiet)
        printf("title %s\nauthor %s\nchapters %u\n", epub.header.title, epub.header.author,
               epub.header.chapter_count);
    for (int i = 0; epub_get_contents(&epub, i, &contents); i++)
    {
        uint32_t anchor = 0;
        snprintf(flat, sizeof(flat), "%s/anchor", folder);
        if (contents.anchor)
            epub_unpack_chapter(&epub, contents.chapter, contents.anchor, flat, &work, &anchor);
        if (!quiet)
            printf("contents %d %d %u %s\n", contents.chapter, contents.depth, anchor, contents.title);
    }
    for (unsigned i = 0; i < epub.header.chapter_count; i++)
    {
        snprintf(flat, sizeof(flat), "%s/%u.flat", folder, i);
        enum unpack_result result = epub_unpack_chapter(&epub, i, 0, flat, &work, NULL);
        if (!quiet)
            printf("chapter %u %d\n", i, result == UNPACK_COMPLETE);
        if (quiet && layout_open(&layout, flat))
        {
            static struct layout_page page;
            layout.width = 128; layout.height = 160;
            layout.font = (struct layout_font){ test_width, test_height, NULL, NULL };
            for (uint32_t at = 0; at < layout.size; at = page.next)
                layout_forward(&layout, at, &page);
            layout_backward(&layout, layout.size, &page);
            layout_close(&layout);
        }
    }
    epub_close(&epub);
    return 0;
}

/* The text of the page's lines must be that of the file: no character lost,
 * none twice, nothing past the margin. */
static int check_lines(const struct layout_page *page, FILE *text)
{
    for (int i = 0; i < page->line_count; i++)
    {
        const struct layout_line *line = &page->lines[i];
        struct layout_cursor cursor;
        struct layout_run run;
        int right = line->x;
        layout_line_start(line, &cursor);
        while (layout_next_run(&layout, line, &cursor, &run))
        {
            fputs(run.text, text);
            fputc(' ', text);
            right = run.x + run.width;
        }
        fputc('\n', text);
        uint32_t last = line->end - 1;
        if (line->end > line->start && line->kind != FLAT_PREFORMATTED
            && layout_character(&layout, &last) == ' ')
            return fail("line that ends in a space", line->start);
        if (right > layout.width)
            return fail("line past the margin", line->start);
        if (line->stretch && right != layout.width)
            return fail("justified line short of the margin", line->start);
        if (line->y + line->height > layout.height && i)
            return fail("line below the page", line->start);
        if (i && line->start < page->lines[i - 1].next)
            return fail("line out of order", line->start);
    }
    return 0;
}

static int pages(char **arguments, bool stand_ins)
{
    static struct layout_page page, back;
    FILE *text = fopen(arguments[4], "w");
    int count = 0;

    if (!layout_open(&layout, arguments[0]))
        return fail("open", 0);
    layout.width = atoi(arguments[1]);
    layout.height = atoi(arguments[2]);
    layout.justify = atoi(arguments[3]);
    layout.line_gap = 1;
    layout.font = (struct layout_font){ test_width, test_height,
                                        stand_ins ? test_stand_in : NULL, NULL };
    for (uint32_t at = 0; at < layout.size; at = page.next, count++)
    {
        layout_forward(&layout, at, &page);
        if (page.start != at)
            return fail("page starts elsewhere", at);
        if (page.next <= at)
            return fail("page without progress", at);
        if (check_lines(&page, text))
            return 1;
        if (at && !layout_backward(&layout, at, &back))
            return fail("no page before", at);
        if (at && back.next != at)
            return fail("page before doesn't end here", at);
        /* Any offset inside the page must show it from the line that holds it. */
        layout_forward(&layout, (at + page.next) / 2, &back);
        if (back.start > (at + page.next) / 2)
            return fail("offset not on its page", at);
    }
    if (layout_backward(&layout, 0, &back))
        return fail("a page before the start", 0);
    fclose(text);
    layout_close(&layout);
    printf("pages %d\n", count);
    return 0;
}

/* The place in a text is an offset. With any font and screen the page shown for
 * it must hold it, however often they change. */
static int places(const char *flat)
{
    static const struct { int width, height, letter; } looks[] = {
        { 128, 160, 1 }, { 240, 320, 2 }, { 128, 160, 3 }, { 320, 240, 1 }, { 40, 60, 2 } };
    static struct layout_page page;

    if (!layout_open(&layout, flat))
        return fail("open", 0);
    layout.font = (struct layout_font){ test_width, test_height, NULL, NULL };
    /* A cover without text has no place to keep. */
    for (int share = 0; share < 40 && layout.size; share++)
    {
        uint32_t place = (uint64_t)layout.size * share / 40;
        for (unsigned i = 0; i < sizeof(looks) / sizeof(looks[0]); i++)
        {
            layout.width = looks[i].width;
            layout.height = looks[i].height;
            letter_size = looks[i].letter;
            layout_forward(&layout, place, &page);
            if (page.start > place || page.next <= place)
                return fail("the place is not on its page", place);
        }
    }
    layout_close(&layout);
    return 0;
}

/* Every piece of a link's text leads to the link that the page lists. */
static int check_finding(const struct layout_page *page)
{
    for (int i = 0; i < page->line_count; i++)
    {
        const struct layout_line *line = &page->lines[i];
        struct layout_cursor cursor;
        struct layout_run run, near;
        layout_line_start(line, &cursor);
        while (layout_next_run(&layout, line, &cursor, &run))
        {
            uint32_t found = 0, at = 0;
            int x = run.x + run.width / 2, y = line->y + line->height / 2;
            bool is_link = links_find(&layout, page, x, y, 0, &near, &found);
            if (is_link != !!(run.style & LAYOUT_LINK))
                return fail("the wrong text is a link", run.start);
            while (is_link && links_next(&layout, page, &at) && at != found)
                ;
            if (is_link && at != found)
                return fail("a link that the page doesn't list", run.start);
        }
    }
    return 0;
}

static int picture(char **arguments)
{
    char index[512], scratch[512], path[512];
    struct epub epub;

    snprintf(index, sizeof(index), "%s/index", arguments[1]);
    snprintf(scratch, sizeof(scratch), "%s/scratch", arguments[1]);
    snprintf(path, sizeof(path), "%s/picture", arguments[1]);
    if (epub_open(&epub, arguments[0], stamp_of(arguments[0]), index, scratch, &work) != EPUB_OK)
        return 1;
    bool complete = epub_unpack_picture(&epub, strtoul(arguments[2], NULL, 10), path,
                                        sizeof(path), &work);
    epub_close(&epub);
    return !complete;
}

static int links(char **arguments)
{
    static struct layout_page page;

    if (!layout_open(&layout, arguments[0]))
        return fail("open", 0);
    layout.width = atoi(arguments[1]);
    layout.height = atoi(arguments[2]);
    layout.font = (struct layout_font){ test_width, test_height, NULL, NULL };
    for (uint32_t start = 0; start < layout.size; start = page.next)
    {
        uint32_t at = 0;
        layout_forward(&layout, start, &page);
        while (links_next(&layout, &page, &at))
        {
            uint32_t end = at;
            while (layout_character(&layout, &end) >= ' ')
                ;
            if (end <= page.lines[0].start + 1)
                return fail("a link from the page before", at);
            char text[60];
            struct flat_link target = links_target(&layout, at);
            links_text(&layout, at, text, sizeof(text));
            printf("%s %u %u %d\n", text, target.path, target.anchor, links_is_note(text));
        }
        if (check_finding(&page))
            return 1;
        puts("--");
    }
    layout_close(&layout);
    return 0;
}

static int words(const char *flat)
{
    struct word word;
    uint32_t at = 0;

    if (!layout_open(&layout, flat))
        return fail("open", 0);
    while (words_next(&layout, &at, &word))
        printf("%s %d\n", word.text, word.pause);
    puts("--");
    for (uint32_t last = layout.size; at && last; last = at)
    {
        at = words_sentence_before(&layout, last);
        uint32_t start = at;
        if (at >= last)
            return fail("no way back", at);
        if (words_next(&layout, &start, &word))
            puts(word.text);
    }
    layout_close(&layout);
    return 0;
}

/* wanted: the chapter to save while the last page of a walk shows, or -1 for
 * that of the page itself. The steps: n a note, l another link, both from the
 * next chapter; > and < turn a page; b goes back; w reads word by word. */
static int trail_case(const char *steps, int wanted, int length)
{
    struct book_place text = { -1, 0 };
    int chapter = 0;

    trail_clear();
    for (const char *step = steps; *step; step++)
    {
        if (*step == 'n' || *step == 'l')
            trail_follow((struct book_place){ chapter++, 0 }, *step == 'n');
        else if (*step == '>' || *step == '<')
            trail_turn_page(*step == '>' ? 1 : -1);
        else if (*step == 'b')
            trail_cut(trail_length() - 1);
        else
            trail_read_here();
    }
    if (!trail_is_in_note(&text))
        text.chapter = -1;
    if ((int)text.chapter == wanted && trail_length() == length)
        return 0;
    printf("FAIL %s: place %d, %d links\n", steps, (int)text.chapter, trail_length());
    return 1;
}

static int trail(void)
{
    return trail_case("", -1, 0) | trail_case("n", 0, 1) | trail_case("l", -1, 1)
         | trail_case("n>>>", 0, 1) | trail_case("n>>>>", -1, 1)     /* it is read, not looked at */
         | trail_case("n>>>><", -1, 1) | trail_case("nb", -1, 0)
         | trail_case("l>>n", 1, 2)                                  /* the note's own link counts */
         | trail_case("nnn", 0, 3) | trail_case("nln", 2, 3)
         | trail_case("n>>>>n", 1, 2) | trail_case("nw", -1, 1)
         | trail_case("l>>nb", -1, 1)
         | trail_case("lllllllln", 8, 8)
         | trail_case("l>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>", -1, 1)
         | trail_case("l>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>", -1, 0);
}

static int font_name(const char *path, const char *text)
{
    static struct font_name picture;

    if (!font_name_read(&picture, path, text))
        return 1;
    for (int y = 0; y < picture.height; y++)
    {
        for (int x = 0; x < picture.width; x++)
            putchar(font_name_pixel(&picture, x, y) ? '#' : '.');
        putchar('\n');
    }
    return 0;
}

int main(int count, char **arguments)
{
    if (count == 4 && !strcmp(arguments[1], "font-name"))
        return font_name(arguments[2], arguments[3]);
    if (count == 2 && !strcmp(arguments[1], "trail"))
        return trail();
    if (count == 4 && !strcmp(arguments[1], "dump"))
        return dump(arguments[2], arguments[3], false);
    if (count == 4 && !strcmp(arguments[1], "survive"))
        return dump(arguments[2], arguments[3], true);
    if (count == 3 && !strcmp(arguments[1], "places"))
        return places(arguments[2]);
    if (count == 3 && !strcmp(arguments[1], "words"))
        return words(arguments[2]);
    if (count >= 4 && !strcmp(arguments[1], "text"))
    {
        struct text_options options = { 0 };
        if (count >= 6)
            options = (struct text_options){ atoi(arguments[4]), atoi(arguments[5]),
                                             count > 6 ? atoi(arguments[6]) : 0 };
        static struct plain_text_work text_work;
        return plain_text_unpack(arguments[2], options, arguments[3], &text_work) != UNPACK_COMPLETE;
    }
    if (count == 5 && !strcmp(arguments[1], "links"))
        return links(arguments + 2);
    if (count == 5 && !strcmp(arguments[1], "picture"))
        return picture(arguments + 2);
    if (count == 7 && !strcmp(arguments[1], "pages"))
        return pages(arguments + 2, false);
    if (count == 7 && !strcmp(arguments[1], "stand-ins"))
        return pages(arguments + 2, true);
    return 2;
}
