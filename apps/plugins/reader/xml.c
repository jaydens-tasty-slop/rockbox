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
#include "xml.h"
#include "reader_io.h"
#include "reader_string.h"

enum { IN_TEXT, IN_ENTITY, IN_TAG, IN_COMMENT, IN_CDATA };

static const struct { char name[8]; uint16_t character; } entities[] = {
    { "amp", '&' }, { "lt", '<' }, { "gt", '>' }, { "quot", '"' }, { "apos", '\'' },
    { "nbsp", 0xa0 }, { "shy", 0xad }, { "copy", 0xa9 }, { "reg", 0xae }, { "deg", 0xb0 },
    { "laquo", 0xab }, { "raquo", 0xbb }, { "middot", 0xb7 }, { "frac12", 0xbd },
    { "frac14", 0xbc }, { "pound", 0xa3 }, { "sect", 0xa7 }, { "para", 0xb6 },
    { "times", 0xd7 }, { "ndash", 0x2013 }, { "mdash", 0x2014 }, { "lsquo", 0x2018 },
    { "rsquo", 0x2019 }, { "sbquo", 0x201a }, { "ldquo", 0x201c }, { "rdquo", 0x201d },
    { "bdquo", 0x201e }, { "bull", 0x2022 }, { "hellip", 0x2026 }, { "trade", 0x2122 },
    { "euro", 0x20ac }, { "ensp", 0x2002 }, { "emsp", 0x2003 }, { "thinsp", 0x2009 },
    { "dagger", 0x2020 }, { "aacute", 0xe1 }, { "agrave", 0xe0 }, { "acirc", 0xe2 },
    { "auml", 0xe4 }, { "aring", 0xe5 }, { "aelig", 0xe6 }, { "ccedil", 0xe7 },
    { "eacute", 0xe9 }, { "egrave", 0xe8 }, { "ecirc", 0xea }, { "euml", 0xeb },
    { "iacute", 0xed }, { "icirc", 0xee }, { "iuml", 0xef }, { "ntilde", 0xf1 },
    { "oacute", 0xf3 }, { "ograve", 0xf2 }, { "ocirc", 0xf4 }, { "ouml", 0xf6 },
    { "oslash", 0xf8 }, { "uacute", 0xfa }, { "ugrave", 0xf9 }, { "ucirc", 0xfb },
    { "uuml", 0xfc }, { "szlig", 0xdf }, { "Eacute", 0xc9 }, { "Agrave", 0xc0 },
    { "Auml", 0xc4 }, { "Ouml", 0xd6 }, { "Uuml", 0xdc }, { "oelig", 0x153 },
};

int xml_put_utf8(char *to, uint32_t character)
{
    if (character < 0x80)
    {
        to[0] = character;
        return 1;
    }
    if (character < 0x800)
    {
        to[0] = 0xc0 | character >> 6;
        to[1] = 0x80 | (character & 63);
        return 2;
    }
    if (character < 0x10000)
    {
        to[0] = 0xe0 | character >> 12;
        to[1] = 0x80 | (character >> 6 & 63);
        to[2] = 0x80 | (character & 63);
        return 3;
    }
    to[0] = 0xf0 | character >> 18;
    to[1] = 0x80 | (character >> 12 & 63);
    to[2] = 0x80 | (character >> 6 & 63);
    to[3] = 0x80 | (character & 63);
    return 4;
}

static int digit_value(char digit)
{
    if (digit >= '0' && digit <= '9')
        return digit - '0';
    digit |= 0x20;
    return digit >= 'a' && digit <= 'f' ? digit - 'a' + 10 : 99;
}

/* 0 if it is no number, or no character text can have. */
static uint32_t parse_number(const char *text, int size)
{
    int base = 10;
    uint32_t value = 0;

    if (size && (*text | 0x20) == 'x')
    {
        base = 16;
        text++;
        size--;
    }
    for (int i = 0; i < size; i++)
    {
        int digit = digit_value(text[i]);
        if (digit >= base || value > 0x10ffff)
            return 0;
        value = value * base + digit;
    }
    bool surrogate = value >= 0xd800 && value < 0xe000;
    return value < 0x20 || value > 0x10ffff || surrogate ? 0 : value;
}

/* name is what stands between & and ;. */
static uint32_t find_entity(const char *name, int size)
{
    if (size > 1 && name[0] == '#')
        return parse_number(name + 1, size - 1);
    for (unsigned i = 0; i < sizeof(entities) / sizeof(*entities); i++)
        if (!strncmp(entities[i].name, name, size) && !entities[i].name[size])
            return entities[i].character;
    return 0;
}

static void parse(void *context, const char *data, int size);

static bool is_space(char character)
{
    return character == ' ' || character == '\t' || character == '\n' || character == '\r';
}

static void send_text(struct xml *xml, const char *text, int size)
{
    if (size > 0)
        xml->handler->text(xml->context, text, size);
}

/* An unknown entity is shown as it is written. */
static void end_entity(struct xml *xml, bool closed)
{
    char text[4];
    uint32_t character = closed && xml->entity_size < 8
                       ? find_entity(xml->entity, xml->entity_size) : 0;
    if (character)
        send_text(xml, text, xml_put_utf8(text, character));
    else
    {
        send_text(xml, "&", 1);
        send_text(xml, xml->entity, xml->entity_size);
        if (closed)
            send_text(xml, ";", 1);
    }
    xml->state = IN_TEXT;
}

static void read_name(const char *tag, char *name, int size)
{
    int length = 0;
    for (; *tag && !is_space(*tag) && *tag != '/'; tag++)
    {
        if (*tag == ':')
            length = 0;
        else if (length < size - 1)
            name[length++] = *tag >= 'A' && *tag <= 'Z' ? *tag | 0x20 : *tag;
    }
    name[length] = '\0';
}

static void end_tag(struct xml *xml)
{
    char name[16];
    enum xml_tag_kind kind = XML_OPEN;
    const char *start = xml->tag;

    xml->state = IN_TEXT;
    xml->tag[xml->tag_size] = '\0';
    if (*start == '!' || *start == '?')
        return;
    if (*start == '/')
    {
        kind = XML_CLOSE;
        start++;
    }
    else if (xml->tag_size && xml->tag[xml->tag_size - 1] == '/')
        kind = XML_EMPTY;
    read_name(start, name, sizeof(name));
    if (name[0])
        xml->handler->tag(xml->context, xml, name, kind);
}

/* "a < b" is text, though a book shouldn't have it unescaped. */
static bool starts_tag(char character)
{
    char lower = character | 0x20;
    return (lower >= 'a' && lower <= 'z') || character == '/' || character == '!'
        || character == '?';
}

static void feed_tag(struct xml *xml, char character)
{
    if (!xml->tag_size && !starts_tag(character))
    {
        xml->state = IN_TEXT;
        send_text(xml, "<", 1);
        parse(xml, &character, 1);
        return;
    }
    if (xml->quote)
    {
        if (character == xml->quote)
            xml->quote = 0;
    }
    else if (character == '>')
    {
        end_tag(xml);
        return;
    }
    else if ((character == '"' || character == '\'') && xml->tag[0] != '!')
        xml->quote = character;
    if (xml->tag_size < XML_TAG_SIZE - 1)
        xml->tag[xml->tag_size++] = character;
    xml->dashes = 0;
    if (xml->tag_size == 3 && !memcmp(xml->tag, "!--", 3))
        xml->state = IN_COMMENT;
    else if (xml->tag_size == 8 && !memcmp(xml->tag, "![CDATA[", 8))
        xml->state = IN_CDATA;
}

/* Comments end with two dashes and >, CDATA with two brackets and >. */
static bool at_end_mark(struct xml *xml, char character, char mark)
{
    if (character == '>' && xml->dashes >= 2)
    {
        xml->state = IN_TEXT;
        return true;
    }
    xml->dashes = character != mark ? 0 : xml->dashes < 2 ? xml->dashes + 1 : 2;
    return false;
}

static void feed_cdata(struct xml *xml, char character)
{
    int held = xml->dashes;
    if (at_end_mark(xml, character, ']'))
        return;
    /* Brackets are held back until it's clear they aren't the end. */
    if (character == ']')
    {
        if (held == 2)
            send_text(xml, "]", 1);
        return;
    }
    send_text(xml, "]]", held);
    send_text(xml, &character, 1);
}

static void feed_entity(struct xml *xml, char character)
{
    if (character == ';')
        end_entity(xml, true);
    else if (character == '&' || character == '<' || is_space(character)
             || xml->entity_size == XML_ENTITY_SIZE)
    {
        end_entity(xml, false);
        parse(xml, &character, 1);
    }
    else
        xml->entity[xml->entity_size++] = character;
}

static void feed_special(struct xml *xml, char character)
{
    switch (xml->state)
    {
    case IN_ENTITY:
        feed_entity(xml, character);
        break;
    case IN_TAG:
        feed_tag(xml, character);
        break;
    case IN_COMMENT:
        at_end_mark(xml, character, '-');
        break;
    case IN_CDATA:
        feed_cdata(xml, character);
        break;
    }
}

void xml_start(struct xml *xml, const struct xml_handler *handler, void *context)
{
    memset(xml, 0, offsetof(struct xml, tag));
    xml->handler = handler;
    xml->context = context;
    clean_start(&xml->cleaner, parse, xml);
}

static void parse(void *context, const char *data, int size)
{
    struct xml *xml = context;
    int start = 0;
    for (int i = 0; i < size; i++)
    {
        if (xml->state != IN_TEXT)
        {
            feed_special(xml, data[i]);
            start = i + 1;
        }
        else if (data[i] == '<' || data[i] == '&')
        {
            send_text(xml, data + start, i - start);
            start = i + 1;
            xml->state = data[i] == '<' ? IN_TAG : IN_ENTITY;
            xml->tag_size = xml->entity_size = 0;
            xml->quote = xml->dashes = 0;
        }
    }
    if (xml->state == IN_TEXT)
        send_text(xml, data + start, size - start);
}

void xml_feed(struct xml *xml, const char *data, int size)
{
    clean_feed(&xml->cleaner, data, size);
}

void xml_finish(struct xml *xml)
{
    clean_finish(&xml->cleaner);
    if (xml->state == IN_ENTITY)
        end_entity(xml, false);
}

static void copy_value(char *value, size_t size, const char *from, const char *end)
{
    size_t length = 0;
    while (from < end && length + 4 < size)
    {
        const char *stop = *from == '&' ? memchr(from, ';', end - from) : NULL;
        uint32_t character = stop ? find_entity(from + 1, stop - from - 1) : 0;
        if (character)
        {
            length += xml_put_utf8(value + length, character);
            from = stop + 1;
        }
        else
            value[length++] = *from++;
    }
    value[length] = '\0';
    clean_cut_end(value);
}

static const char *skip_space(const char *text)
{
    while (is_space(*text))
        text++;
    return text;
}

bool xml_attribute(const struct xml *xml, const char *name, char *value, size_t size)
{
    size_t name_length = strlen(name);
    const char *at = xml->tag;

    while (*at && !is_space(*at))
        at++;
    while (*(at = skip_space(at)))
    {
        const char *start = at;
        while (*at && !is_space(*at) && *at != '=')
            at++;
        size_t length = at - start;
        at = skip_space(at);
        if (*at != '=')
        {
            if (at == start)
                return false;
            continue;
        }
        at = skip_space(at + 1);
        char quote = *at == '"' || *at == '\'' ? *at++ : 0;
        const char *text = at;
        while (*at && (quote ? *at != quote : !is_space(*at)))
            at++;
        if (length == name_length && !memcmp(start, name, length))
        {
            copy_value(value, size, text, at);
            return true;
        }
        if (*at)
            at++;
    }
    return false;
}
