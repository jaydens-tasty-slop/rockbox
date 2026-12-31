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
/* A small push parser for the XML and XHTML inside books. It is forgiving:
 * anything that isn't markup is text, and nothing has to be closed. */
#ifndef READER_XML_H
#define READER_XML_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "clean_text.h"

#define XML_TAG_SIZE     1024
#define XML_ENTITY_SIZE  12

enum xml_tag_kind { XML_OPEN, XML_CLOSE, XML_EMPTY };

struct xml;

struct xml_handler
{
    /* name has no namespace prefix and is in lower case. */
    void (*tag)(void *context, struct xml *xml, const char *name, enum xml_tag_kind kind);
    /* UTF-8, entities resolved, in pieces of any size. */
    void (*text)(void *context, const char *text, int size);
};

struct xml
{
    const struct xml_handler *handler;
    void *context;
    struct text_cleaner cleaner;    /* what is fed goes through it first */
    uint8_t state;
    char quote;
    uint8_t dashes;                 /* '-' or ']' seen in a row */
    int tag_size;
    int entity_size;
    char tag[XML_TAG_SIZE];         /* longer tags lose their end */
    char entity[XML_ENTITY_SIZE];
};

void xml_start(struct xml *xml, const struct xml_handler *handler, void *context);
void xml_feed(struct xml *xml, const char *data, int size);
void xml_finish(struct xml *xml);
/* Only inside a tag callback. False if the tag doesn't have the attribute. */
bool xml_attribute(const struct xml *xml, const char *name, char *value, size_t size);
/* Appends a character as UTF-8 and returns its size, 1 to 4. */
int xml_put_utf8(char *to, uint32_t character);

#endif
