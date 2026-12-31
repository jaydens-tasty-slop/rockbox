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
#include "xhtml.h"
#include "paths.h"
#include "reader_string.h"

/* A tag closed more often than it was opened must not go below none. */
static void count_open(int *count, bool opened)
{
    if (opened)
        ++*count;
    else if (*count)
        --*count;
}

static bool is_one_of(const char *name, const char *const *names)
{
    for (; *names; names++)
        if (!strcmp(name, *names))
            return true;
    return false;
}

static void start_paragraph(struct xhtml *xhtml)
{
    enum flat_kind kind = FLAT_BODY;
    if (xhtml->preformatted)
        kind = FLAT_PREFORMATTED;
    else if (xhtml->heading)
        kind = xhtml->heading <= 2 ? FLAT_HEADING : FLAT_SUBHEADING;
    flat_paragraph(&xhtml->writer, kind, xhtml->quotes + xhtml->lists);
}

static void start_item(struct xhtml *xhtml)
{
    char number[8];
    int length = 0;
    int level = xhtml->lists < XHTML_LIST_DEPTH ? xhtml->lists : XHTML_LIST_DEPTH;
    int value = level ? xhtml->item_number[level - 1] : -1;

    flat_paragraph(&xhtml->writer, FLAT_LIST_ITEM, xhtml->quotes + xhtml->lists);
    if (value < 0)
    {
        flat_text(&xhtml->writer, "\xe2\x80\xa2 ", 4);
        return;
    }
    xhtml->item_number[level - 1]++;
    for (int divisor = 10000; divisor; divisor /= 10)
        if (value >= divisor || divisor == 1)
            number[length++] = '0' + value / divisor % 10;
    number[length++] = '.';
    number[length++] = ' ';
    flat_text(&xhtml->writer, number, length);
}

static void list_tag(struct xhtml *xhtml, bool numbered, bool opened)
{
    count_open(&xhtml->lists, opened);
    if (opened && xhtml->lists <= XHTML_LIST_DEPTH)
        xhtml->item_number[xhtml->lists - 1] = numbered ? 1 : -1;
    start_paragraph(xhtml);
}

static void update_style(struct xhtml *xhtml)
{
    xhtml->writer.style = (xhtml->bold ? FLAT_BOLD : 0) | (xhtml->italic ? FLAT_ITALIC : 0);
}

/* Not "", "#", or "https:" and the like, which come before any slash. */
static bool leads_into_book(const char *href)
{
    if (href[0] == '#')
        return href[1];
    for (const char *at = href; *at && *at != '/' && *at != '#'; at++)
        if (*at == ':')
            return false;
    return href[0];
}

#ifdef READER_PICTURES
/* Covers are left out: such a large JPEG takes half a minute on the YP3. */
static bool can_be_shown(const char *file)
{
    static const char *const endings[] = { ".png", ".jpg", ".jpeg", ".gif", ".bmp" };
    const char *ending = strrchr(file, '.');

    for (int i = 0; ending && i < (int)(sizeof(endings) / sizeof(endings[0])); i++)
        if (!strcasecmp(ending, endings[i]))
            return !strcasestr(file, "cover");
    return false;
}

/* Makes the text up to flat_link_end() a link to the picture. */
static void start_picture(struct xhtml *xhtml)
{
    char *file = xhtml->description;

    if (!xml_attribute(&xhtml->xml, "src", file, ARCHIVE_NAME_SIZE)
        || !leads_into_book(file) || !can_be_shown(file))
        return;
    struct flat_link link = link_target(xhtml->path, file);
    link.anchor = FLAT_PICTURE;
    flat_link(&xhtml->writer, link);
}
#endif

static bool read_description(struct xhtml *xhtml)
{
    return xml_attribute(&xhtml->xml, "alt", xhtml->description, XHTML_DESCRIPTION_SIZE)
        && xhtml->description[0];
}

static void image_tag(struct xhtml *xhtml)
{
    bool in_link = xhtml->writer.link_number;

    if (!read_description(xhtml))
        return;
    flat_text(&xhtml->writer, " ", 1);
#ifdef READER_PICTURES
    if (!in_link)
        start_picture(xhtml);
    read_description(xhtml);        /* again: its memory was needed */
#endif
    size_t length = strlen(xhtml->description);
    /* A value that is cut ends up to 8 bytes before the end of its memory. */
    bool is_cut = length + 8 >= XHTML_DESCRIPTION_SIZE;
    flat_text(&xhtml->writer, "[", 1);
    flat_text(&xhtml->writer, xhtml->description, length);
    if (is_cut)
        flat_text(&xhtml->writer, "\u2026", strlen("\u2026"));
    flat_text(&xhtml->writer, "]", 1);
    if (!in_link)
        flat_link_end(&xhtml->writer);
    flat_text(&xhtml->writer, " ", 1);
}

/* Tags that change the look of words. False for any other tag. */
static bool inline_tag(struct xhtml *xhtml, const char *name, bool opened)
{
    static const char *const bold[] = { "b", "strong", "th", NULL };
    static const char *const italic[] = { "i", "em", "cite", "dfn", "var", NULL };

    if (is_one_of(name, bold))
        count_open(&xhtml->bold, opened);
    else if (is_one_of(name, italic))
        count_open(&xhtml->italic, opened);
    else
        return false;
    update_style(xhtml);
    return true;
}

static void start_link(struct xhtml *xhtml)
{
    char *href = xhtml->description;

    if (xml_attribute(&xhtml->xml, "href", href, ARCHIVE_NAME_SIZE) && leads_into_book(href))
        flat_link(&xhtml->writer, link_target(xhtml->path, href));
}

/* A footnote's number goes in brackets, so "word" and "1" don't become
 * "word1". The brackets wait for the text: some books bring their own. */
static void link_tag(struct xhtml *xhtml, bool opened)
{
    char type[32];
    if (!opened)
    {
        if (xhtml->note == NOTE_OPEN)
            flat_text(&xhtml->writer, "]", 1);
        xhtml->note = NOTE_NONE;
        xhtml->link_is_empty = false;
        flat_link_end(&xhtml->writer);
        return;
    }
    start_link(xhtml);
    xhtml->link_is_empty = true;
    if (xhtml->raised || (xml_attribute(&xhtml->xml, "epub:type", type, sizeof(type))
                               && strstr(type, "noteref")))
        xhtml->note = NOTE_STARTS;
}

static void sup_tag(struct xhtml *xhtml, bool opened)
{
    count_open(&xhtml->raised, opened);
    if (opened && xhtml->link_is_empty)
        xhtml->note = NOTE_STARTS;
}

/* The reading of a Chinese or Japanese word stands above it in print. Here it
 * follows in parentheses. */
static bool ruby_tag(struct xhtml *xhtml, const char *name, bool opened)
{
    if (!strcmp(name, "rt"))
        flat_text(&xhtml->writer, opened ? "(" : ")", 1);
    else if (strcmp(name, "ruby"))
        return false;
    return true;
}

static void cell_tag(struct xhtml *xhtml, bool opened)
{
    if (opened && xhtml->cell)
        flat_text(&xhtml->writer, " \xc2\xb7 ", 4);
    xhtml->cell = true;
}

static void block_tag(struct xhtml *xhtml, const char *name, bool opened)
{
    static const char *const blocks[] = {
        "p", "div", "section", "article", "aside", "header", "footer", "figure",
        "figcaption", "table", "dl", "dt", "dd", "body", "address", "nav", "main",
        "caption", NULL };

    if (name[0] == 'h' && name[1] >= '1' && name[1] <= '6' && !name[2])
        xhtml->heading = opened ? name[1] - '0' : 0;
    else if (!strcmp(name, "blockquote"))
        count_open(&xhtml->quotes, opened);
    else if (!strcmp(name, "pre"))
        count_open(&xhtml->preformatted, opened);
    else if (!strcmp(name, "tr"))
        xhtml->cell = false;
    else if (!is_one_of(name, blocks))
        return;
    /* The paragraph inside a list item goes on from its bullet or number. */
    bool after_bullet = opened && xhtml->writer.open && xhtml->writer.kind == FLAT_LIST_ITEM
        && xhtml->writer.offset - xhtml->writer.paragraph_start < FLAT_HEADER_SIZE + 8;
    if (!after_bullet)
        start_paragraph(xhtml);
}

static void note_anchor(struct xhtml *xhtml)
{
    char id[128];
    if (!xhtml->wanted_anchor || xhtml->anchor_offset
        || !(xml_attribute(&xhtml->xml, "id", id, sizeof(id))
             || xml_attribute(&xhtml->xml, "name", id, sizeof(id)))
        || text_hash(id) != xhtml->wanted_anchor)
        return;
    xhtml->anchor_offset = xhtml->writer.offset;
}

static void open_or_close(struct xhtml *xhtml, const char *name, bool opened)
{
    if (!strcmp(name, "ul") || !strcmp(name, "ol"))
        list_tag(xhtml, name[0] == 'o', opened);
    else if (!strcmp(name, "li"))
        opened ? start_item(xhtml) : start_paragraph(xhtml);
    else if (!strcmp(name, "sup"))
        sup_tag(xhtml, opened);
    else if (!strcmp(name, "a"))
        link_tag(xhtml, opened);
    else if (ruby_tag(xhtml, name, opened))
        return;
    else if (!strcmp(name, "td"))
        cell_tag(xhtml, opened);
    else if (!inline_tag(xhtml, name, opened))
        block_tag(xhtml, name, opened);
    else if (!strcmp(name, "th"))
        cell_tag(xhtml, opened);
}

static void handle_tag(void *context, struct xml *xml, const char *name,
                       enum xml_tag_kind kind)
{
    static const char *const skipped[] = { "head", "script", "style", "svg", "template",
                                          "rp", NULL };
    struct xhtml *xhtml = context;

    (void)xml;
    if (is_one_of(name, skipped))
    {
        if (kind != XML_EMPTY)
            count_open(&xhtml->skipped, kind == XML_OPEN);
        return;
    }
    /* A head or style that is never closed must not swallow the chapter. */
    if (!strcmp(name, "body"))
        xhtml->skipped = 0;
    if (xhtml->skipped)
        return;
    if (!strcmp(name, "br") && kind != XML_CLOSE)
        flat_break(&xhtml->writer);
    else if (!strcmp(name, "hr") && kind != XML_CLOSE)
        flat_rule(&xhtml->writer);
    else if (!strcmp(name, "img") && kind != XML_CLOSE)
        image_tag(xhtml);
    else
    {
        open_or_close(xhtml, name, kind != XML_CLOSE);
        if (kind == XML_EMPTY)
            open_or_close(xhtml, name, false);
    }
    if (kind != XML_CLOSE)
        note_anchor(xhtml);
}

static void handle_text(void *context, const char *text, int size)
{
    struct xhtml *xhtml = context;
    if (xhtml->skipped)
        return;
    if (xhtml->note == NOTE_STARTS)
    {
        bool bracketed = text[0] == '[' || text[0] == '(';
        if (!bracketed)
            flat_text(&xhtml->writer, "[", 1);
        xhtml->note = bracketed ? NOTE_NONE : NOTE_OPEN;
    }
    for (int i = 0; i < size && xhtml->link_is_empty; i++)
        xhtml->link_is_empty = (unsigned char)text[i] <= ' ';
    flat_text(&xhtml->writer, text, size);
}

void xhtml_start(struct xhtml *xhtml, int file, uint32_t wanted_anchor)
{
    static const struct xml_handler handler = { handle_tag, handle_text };
    memset(xhtml, 0, sizeof(*xhtml));
    xml_start(&xhtml->xml, &handler, xhtml);
    flat_start(&xhtml->writer, file);
    xhtml->wanted_anchor = wanted_anchor;
}

bool xhtml_feed(void *context, const uint8_t *data, int size)
{
    struct xhtml *xhtml = context;
    xml_feed(&xhtml->xml, (const char *)data, size);
    return !xhtml->writer.failed;
}

enum unpack_result xhtml_finish(struct xhtml *xhtml, bool complete)
{
    xml_finish(&xhtml->xml);
    return flat_finish(&xhtml->writer, complete);
}
