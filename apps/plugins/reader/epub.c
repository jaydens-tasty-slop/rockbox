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
#include "epub.h"
#include "hash_table.h"
#include "paths.h"
#include "reader_string.h"

/* Changes whenever the layout of the index does. */
#define INDEX_MAGIC      0x32425552

/* A line of the scratch file while indexing: a readable file of the book, or
 * the next one to read, which has only an id. */
struct reference
{
    uint32_t id_hash;
    uint32_t path_hash;             /* 0: of the reading order */
};

static uint32_t chapter_offset(int number)
{
    return sizeof(struct epub_header) + number * sizeof(struct epub_chapter);
}

static uint32_t contents_offset(const struct epub *epub, int number)
{
    return chapter_offset(epub->header.chapter_count)
         + number * sizeof(struct epub_contents);
}

static bool write_at(int file, uint32_t offset, const void *data, int size)
{
    return io_seek(file, offset) == (off_t)offset && io_write(file, data, size) == size;
}

static bool write_chapter(struct epub *epub, int number, const struct epub_chapter *chapter)
{
    return write_at(epub->index, chapter_offset(number), chapter, sizeof(*chapter));
}

static bool write_contents(struct epub *epub, int number, const struct epub_contents *contents)
{
    return write_at(epub->index, contents_offset(epub, number), contents, sizeof(*contents));
}

/* ---- Text of a title ------------------------------------------------------ */

static void set_folder(struct epub_indexer *indexer, const char *path)
{
    const char *slash = strrchr(path, '/');
    int length = slash ? slash + 1 - path : 0;
    memcpy(indexer->folder, path, length);
    indexer->folder[length] = '\0';
}

static void collect_into(struct epub_indexer *indexer, char *to, int size)
{
    to[0] = '\0';
    indexer->collected = to;
    indexer->collected_size = size;
}

static void tidy_end(char *text)
{
    clean_cut_end(text);
    int length = strlen(text);
    while (length && text[length - 1] == ' ')
        length--;
    text[length] = '\0';
}

static void end_collecting(struct epub_indexer *indexer)
{
    if (indexer->collected)
        tidy_end(indexer->collected);
    indexer->collected = NULL;
}

static void collect_text(void *context, const char *text, int size)
{
    struct epub_indexer *indexer = context;
    if (!indexer->collected)
        return;
    int length = strlen(indexer->collected);
    for (int i = 0; i < size && length < indexer->collected_size - 1; i++)
    {
        bool space = (unsigned char)text[i] <= 0x20;
        if (space && (!length || indexer->collected[length - 1] == ' '))
            continue;
        indexer->collected[length++] = space ? ' ' : text[i];
    }
    indexer->collected[length] = '\0';
}

/* ---- Reading one XML file of the book -------------------------------------- */

static bool feed_xml(void *context, const uint8_t *data, int size)
{
    xml_feed(context, (const char *)data, size);
    return true;
}

static bool parse_file(struct epub_indexer *indexer, const char *path,
                       const struct xml_handler *handler)
{
    struct archive_entry entry;
    struct xml *xml = &indexer->work->xml;

    if (!archive_find(&indexer->epub->archive, path, &entry))
    {
        indexer->failed |= indexer->epub->archive.failed;
        return false;
    }
    set_folder(indexer, path);
    indexer->collected = NULL;
    indexer->depth = 0;
    xml_start(xml, handler, indexer);
    bool complete = archive_extract(&indexer->epub->archive, &entry, &indexer->work->inflate,
                                    feed_xml, xml);
    indexer->failed |= indexer->epub->archive.failed;
    return complete && !indexer->failed;
}

/* META-INF/container.xml only says where the package file is. */
static void container_tag(void *context, struct xml *xml, const char *name,
                          enum xml_tag_kind kind)
{
    struct epub_indexer *indexer = context;
    if (kind != XML_CLOSE && !strcmp(name, "rootfile") && !indexer->package_path[0])
        xml_attribute(xml, "full-path", indexer->package_path, ARCHIVE_NAME_SIZE);
}

/* ---- The package file: title, files and reading order ---------------------- */

static void add_reference(struct epub_indexer *indexer, const char *id, uint32_t path_hash)
{
    struct reference reference = { text_hash(id), path_hash };

    if (io_write(indexer->scratch, &reference, sizeof(reference)) != sizeof(reference))
        indexer->failed = true;
    indexer->reference_count++;
}

static void add_item(struct epub_indexer *indexer, struct xml *xml)
{
    char text[ARCHIVE_NAME_SIZE], path[ARCHIVE_NAME_SIZE], properties[64];

    if (!xml_attribute(xml, "href", text, sizeof(text)))
        return;
    decode_percent(text);
    resolve_path(path, sizeof(path), indexer->folder, text);
    if (!xml_attribute(xml, "media-type", text, sizeof(text)))
        text[0] = '\0';
    if (!strcmp(text, "application/x-dtbncx+xml"))
        copy_text(indexer->ncx_path, path, ARCHIVE_NAME_SIZE);
    if (!strstr(text, "html"))
        return;
    if (xml_attribute(xml, "properties", properties, sizeof(properties))
        && strstr(properties, "nav"))
        copy_text(indexer->nav_path, path, ARCHIVE_NAME_SIZE);
    if (indexer->item_count == HASH_LIMIT || !xml_attribute(xml, "id", text, sizeof(text)))
        return;
    add_reference(indexer, text, text_hash(path));
    indexer->item_count++;
}

static void add_to_spine(struct epub_indexer *indexer, struct xml *xml)
{
    char id[ARCHIVE_NAME_SIZE];

    if (indexer->spine_count == HASH_LIMIT || !xml_attribute(xml, "idref", id, sizeof(id)))
        return;
    add_reference(indexer, id, 0);
    indexer->spine_count++;
}

static void package_tag(void *context, struct xml *xml, const char *name,
                        enum xml_tag_kind kind)
{
    struct epub_indexer *indexer = context;
    struct epub_header *header = &indexer->epub->header;

    if (kind == XML_CLOSE)
        end_collecting(indexer);
    else if (!strcmp(name, "item"))
        add_item(indexer, xml);
    else if (!strcmp(name, "itemref"))
        add_to_spine(indexer, xml);
    else if (kind == XML_OPEN && !strcmp(name, "title") && !header->title[0])
        collect_into(indexer, header->title, EPUB_TITLE_SIZE);
    else if (kind == XML_OPEN && !strcmp(name, "creator") && !header->author[0])
        collect_into(indexer, header->author, EPUB_TITLE_SIZE);
}

/* ---- Contents ------------------------------------------------------------- */

/* Adds the collected title with the link in href. */
static void add_contents(struct epub_indexer *indexer)
{
    struct epub_header *header = &indexer->epub->header;

    end_collecting(indexer);
    if (!indexer->contents.title[0] || header->contents_count >= HASH_LIMIT)
        return;
    struct flat_link place = link_target(indexer->folder, indexer->href);
    indexer->contents.path_hash = place.path;
    indexer->contents.anchor = place.anchor;
    indexer->contents.depth = indexer->depth > 0 ? indexer->depth - 1 : 0;
    if (!write_contents(indexer->epub, header->contents_count, &indexer->contents))
        indexer->failed = true;
    header->contents_count++;
}

static void collect_contents_title(struct epub_indexer *indexer)
{
    memset(&indexer->contents, 0, sizeof(indexer->contents));
    collect_into(indexer, indexer->contents.title, EPUB_CONTENTS_SIZE);
}

/* epub 3: <nav epub:type="toc"> with nested <ol>, <li> and <a href>. */
static void nav_tag(void *context, struct xml *xml, const char *name,
                    enum xml_tag_kind kind)
{
    struct epub_indexer *indexer = context;
    char type[32];

    if (!strcmp(name, "nav"))
        indexer->in_contents = kind == XML_OPEN
            && xml_attribute(xml, "epub:type", type, sizeof(type)) && !strcmp(type, "toc");
    if (!indexer->in_contents)
        return;
    if (!strcmp(name, "ol"))
        indexer->depth += kind == XML_OPEN ? 1 : -1;
    else if (strcmp(name, "a"))
        return;
    else if (kind == XML_CLOSE && indexer->collected)
        add_contents(indexer);
    else if (kind == XML_OPEN && xml_attribute(xml, "href", indexer->href, ARCHIVE_NAME_SIZE))
        collect_contents_title(indexer);
}

/* epub 2: nested <navPoint>, each with <text> and then <content src>. */
static void ncx_tag(void *context, struct xml *xml, const char *name,
                    enum xml_tag_kind kind)
{
    struct epub_indexer *indexer = context;

    if (!strcmp(name, "navpoint"))
        indexer->depth += kind == XML_OPEN ? 1 : -1;
    else if (!indexer->depth)
        return;
    else if (!strcmp(name, "text"))
        kind == XML_OPEN ? collect_contents_title(indexer) : end_collecting(indexer);
    else if (!strcmp(name, "content") && kind != XML_CLOSE
             && xml_attribute(xml, "src", indexer->href, ARCHIVE_NAME_SIZE))
        add_contents(indexer);
}

/* ---- Matching the lists of a book ------------------------------------------ */

/* The lists name files by id or path. Each is matched in one pass with a hash
 * table, in the memory that unpacking doesn't need just now. False if the card
 * fails or the reader won't wait. */

static bool read_reference(struct epub_indexer *indexer, int number, struct reference *reference)
{
    return io_go_on(0, 0) && io_read_at(indexer->scratch, number * sizeof(*reference),
                                        reference, sizeof(*reference));
}

/* Writes a chapter with only the path of its file for each id in the reading
 * order. */
static bool match_ids(struct epub_indexer *indexer)
{
    struct epub *epub = indexer->epub;
    struct hash_table *paths = hash_table_start(&indexer->work->inflate);
    struct reference reference;

    for (int i = 0; i < indexer->reference_count; i++)
    {
        if (!read_reference(indexer, i, &reference))
            return false;
        if (reference.path_hash)
            hash_table_add(paths, reference.id_hash, reference.path_hash);
    }
    for (int i = 0; i < indexer->reference_count; i++)
    {
        if (!read_reference(indexer, i, &reference))
            return false;
        const uint32_t *path = reference.path_hash ? NULL
                             : hash_table_find(paths, reference.id_hash);
        if (!path)
            continue;
        struct epub_chapter chapter = { .path_hash = *path };
        if (!write_chapter(epub, epub->header.chapter_count, &chapter))
            return false;
        epub->header.chapter_count++;
    }
    return true;
}

/* Notes in the table where in the zip file each chapter's file is listed. */
static bool find_places(struct epub_indexer *indexer, struct hash_table *places)
{
    struct epub *epub = indexer->epub;
    struct epub_chapter chapter;
    char name[ARCHIVE_NAME_SIZE];
    uint32_t place;

    for (uint32_t i = 0; i < epub->header.chapter_count; i++)
    {
        if (!io_go_on(0, 0) || !epub_get_chapter(epub, i, &chapter))
            return false;
        hash_table_add(places, chapter.path_hash, 0);
    }
    archive_rewind(&epub->archive);
    while (archive_next(&epub->archive, name, &place))
    {
        uint32_t *known = hash_table_find(places, text_hash(name));
        if (known && !*known)
            *known = place;
    }
    return !epub->archive.failed && io_go_on(0, 0);
}

/* A damaged book may claim more than fits. */
static uint32_t add_sizes(uint32_t size, uint32_t more)
{
    return more > UINT32_MAX - size ? UINT32_MAX : size + more;
}

/* Completes the chapters, and drops those whose file is missing. */
static bool match_files(struct epub_indexer *indexer)
{
    struct epub *epub = indexer->epub;
    struct hash_table *places = hash_table_start(&indexer->work->inflate);
    struct epub_chapter chapter;
    uint32_t listed = epub->header.chapter_count, kept = 0;

    if (!find_places(indexer, places))
        return false;
    for (uint32_t i = 0; i < listed; i++)
    {
        if (!io_go_on(0, 0) || !epub_get_chapter(epub, i, &chapter))
            return false;
        const uint32_t *place = hash_table_find(places, chapter.path_hash);
        bool found = place && *place && archive_entry_at(&epub->archive, *place, &chapter.entry);
        if (epub->archive.failed)
            return false;
        if (!found)
            continue;
        if (chapter.entry.size > ARCHIVE_SIZE_LIMIT)
            chapter.entry.size = ARCHIVE_SIZE_LIMIT + 1;    /* it won't be unpacked */
        chapter.text_before = epub->header.text_size;
        epub->header.text_size = add_sizes(epub->header.text_size, chapter.entry.size);
        if (!write_chapter(epub, kept++, &chapter))
            return false;
    }
    epub->header.chapter_count = kept;
    return true;
}

/* Gives each contents line its chapter, and drops those that lead nowhere. */
static bool match_contents(struct epub_indexer *indexer)
{
    struct epub *epub = indexer->epub;
    struct hash_table *numbers = hash_table_start(&indexer->work->inflate);
    struct epub_chapter chapter;
    struct epub_contents *line = &indexer->contents;
    uint32_t listed = epub->header.contents_count, kept = 0;

    for (uint32_t i = 0; i < epub->header.chapter_count; i++)
    {
        if (!io_go_on(0, 0) || !epub_get_chapter(epub, i, &chapter))
            return false;
        hash_table_add(numbers, chapter.path_hash, i);
    }
    for (uint32_t i = 0; i < listed; i++)
    {
        if (!io_go_on(0, 0) || !epub_get_contents(epub, i, line))
            return false;
        const uint32_t *number = hash_table_find(numbers, line->path_hash);
        if (!number)
            continue;
        line->chapter = *number;
        if (!write_contents(epub, kept++, line))
            return false;
    }
    epub->header.contents_count = kept;
    return true;
}

/* ---- The index ------------------------------------------------------------ */

static bool write_header(struct epub *epub, uint32_t magic)
{
    epub->header.magic = magic;
    return write_at(epub->index, 0, &epub->header, sizeof(epub->header));
}

static bool is_protected(struct archive *archive)
{
    struct archive_entry entry;
    return archive_find(archive, "META-INF/rights.xml", &entry)     /* Adobe */
        || archive_find(archive, "META-INF/sinf.xml", &entry)       /* Apple */
        || archive_find(archive, "META-INF/license.lcpl", &entry);  /* Readium LCP */
}

/* Players allow few open files and the music needs some, so no more than two
 * are open at a time: the book and the scratch file while the package file is
 * read, then the scratch file and the index, then the index and the book. */
static bool swap_book_for_index(struct epub_indexer *indexer)
{
    struct epub *epub = indexer->epub;

    archive_close(&epub->archive);
    epub->index = io_create(epub->index_path);
    /* The magic number goes in last, so an unfinished index is never used. */
    return epub->index >= 0 && write_header(epub, 0);
}

static void close_scratch(struct epub_indexer *indexer)
{
    if (indexer->scratch >= 0)
        io_close(indexer->scratch);
    indexer->scratch = -1;
}

static bool swap_scratch_for_book(struct epub_indexer *indexer)
{
    close_scratch(indexer);
    return archive_wake(&indexer->epub->archive, indexer->epub->path);
}

/* A book without usable contents is still readable. */
static void read_contents(struct epub_indexer *indexer, const char *path,
                          const struct xml_handler *handler)
{
    if (!path[0] || indexer->epub->header.contents_count)
        return;
    parse_file(indexer, path, handler);
    if (!match_contents(indexer))
        indexer->failed = true;
}

static enum epub_result read_book(struct epub_indexer *indexer)
{
    static const struct xml_handler container = { container_tag, collect_text };
    static const struct xml_handler package = { package_tag, collect_text };
    static const struct xml_handler nav = { nav_tag, collect_text };
    static const struct xml_handler ncx = { ncx_tag, collect_text };
    struct epub_header *header = &indexer->epub->header;

    if (!parse_file(indexer, "META-INF/container.xml", &container)
        || !parse_file(indexer, indexer->package_path, &package))
        return indexer->failed ? EPUB_CARD_ERROR : EPUB_NOT_A_BOOK;
    if (!swap_book_for_index(indexer) || !match_ids(indexer)
        || !swap_scratch_for_book(indexer) || !match_files(indexer))
        return EPUB_CARD_ERROR;
    if (!header->chapter_count)
        return EPUB_NOT_A_BOOK;
    read_contents(indexer, indexer->nav_path, &nav);
    read_contents(indexer, indexer->ncx_path, &ncx);
    return indexer->failed ? EPUB_CARD_ERROR : EPUB_OK;
}

static enum epub_result build_index(struct epub *epub, const char *scratch_path,
                                    struct epub_work *work)
{
    struct epub_indexer *indexer = &work->indexer;
    enum epub_result result = EPUB_CARD_ERROR;

    if (is_protected(&epub->archive))
        return EPUB_PROTECTED;
    if (epub->archive.failed)
        return EPUB_CARD_ERROR;
    memset(indexer, 0, sizeof(*indexer));
    indexer->epub = epub;
    indexer->work = work;
    indexer->scratch = io_create(scratch_path);
    if (indexer->scratch >= 0)
        result = read_book(indexer);
    if (result == EPUB_OK && !write_header(epub, INDEX_MAGIC))
        result = EPUB_CARD_ERROR;
    close_scratch(indexer);
    return result;
}

/* Not if it was cut off: then its numbers promise more than there is. */
static bool index_is_whole(const struct epub *epub)
{
    const struct epub_header *header = &epub->header;
    return header->chapter_count && header->chapter_count <= HASH_LIMIT
        && header->contents_count <= HASH_LIMIT
        && (uint32_t)io_size(epub->index) >= contents_offset(epub, header->contents_count);
}

static bool open_index(struct epub *epub, uint32_t stamp)
{
    epub->index = io_open(epub->index_path);
    if (epub->index < 0)
        return false;
    if (io_read(epub->index, &epub->header, sizeof(epub->header)) == sizeof(epub->header)
        && epub->header.magic == INDEX_MAGIC && epub->header.stamp == stamp
        && index_is_whole(epub))
        return true;
    io_close(epub->index);
    epub->index = -1;
    return false;
}

enum epub_result epub_open(struct epub *epub, const char *path, uint32_t stamp,
                           const char *index_path, const char *scratch_path,
                           struct epub_work *work)
{
    epub->index = -1;
    epub->path = path;
    copy_text(epub->index_path, index_path, sizeof(epub->index_path));
    if (!archive_open(&epub->archive, path))
        return epub->archive.failed ? EPUB_CARD_ERROR : EPUB_NOT_A_BOOK;
    if (open_index(epub, stamp))
        return EPUB_OK;
    memset(&epub->header, 0, sizeof(epub->header));
    epub->header.stamp = stamp;
    enum epub_result result = build_index(epub, scratch_path, work);
    if (result != EPUB_OK)
        epub_close(epub);
    return result;
}

void epub_rest(struct epub *epub)
{
    if (epub->index >= 0)
        io_close(epub->index);
    epub->index = -1;
    archive_close(&epub->archive);
}

void epub_close(struct epub *epub)
{
    epub_rest(epub);
    memset(&epub->header, 0, sizeof(epub->header));
}

static bool read_index(struct epub *epub, uint32_t offset, void *to, int size)
{
    if (epub->index < 0)
        epub->index = io_open(epub->index_path);
    return epub->index >= 0 && io_read_at(epub->index, offset, to, size);
}

bool epub_get_chapter(struct epub *epub, int number, struct epub_chapter *chapter)
{
    return number >= 0 && (uint32_t)number < epub->header.chapter_count
        && read_index(epub, chapter_offset(number), chapter, sizeof(*chapter));
}

int epub_find_chapter(struct epub *epub, uint32_t path_hash)
{
    struct epub_chapter chapter;

    for (int i = 0; epub_get_chapter(epub, i, &chapter); i++)
        if (chapter.path_hash == path_hash)
            return i;
    return -1;
}

bool epub_get_contents(struct epub *epub, int number, struct epub_contents *contents)
{
    return number >= 0 && (uint32_t)number < epub->header.contents_count
        && read_index(epub, contents_offset(epub, number), contents, sizeof(*contents));
}

enum unpack_result epub_unpack_chapter(struct epub *epub, int number, uint32_t anchor,
                                       const char *flat_path, struct epub_work *work,
                                       uint32_t *anchor_offset)
{
    struct epub_chapter chapter;
    struct xhtml *xhtml = &work->xhtml;

    if (!epub_get_chapter(epub, number, &chapter) || !archive_wake(&epub->archive, epub->path))
        return UNPACK_CARD_ERROR;
    io_close(epub->index);          /* one open file less while unpacking */
    epub->index = -1;
    int file = io_create(flat_path);
    if (file < 0)
        return UNPACK_CARD_ERROR;
    xhtml_start(xhtml, file, anchor);
    archive_name(&epub->archive, &chapter.entry, xhtml->path);
    bool complete = archive_extract(&epub->archive, &chapter.entry, &work->inflate,
                                    xhtml_feed, xhtml);
    enum unpack_result result = xhtml_finish(xhtml, complete);
    io_close(file);
    if (anchor_offset)
        *anchor_offset = xhtml->anchor_offset;
    return result;
}

/* ---- Pictures --------------------------------------------------------------------- */

#ifdef READER_PICTURES
static bool find_file(struct archive *archive, uint32_t path_hash, char *name,
                      struct archive_entry *entry)
{
    uint32_t place;

    archive_rewind(archive);
    while (io_go_on(0, 0) && archive_next(archive, name, &place))
        if (text_hash(name) == path_hash)
            return archive_entry_at(archive, place, entry);
    return false;
}

static bool write_picture(void *context, const uint8_t *data, int size)
{
    return io_write(*(int *)context, data, size) == size;
}

bool epub_unpack_picture(struct epub *epub, uint32_t path_hash, char *path, size_t size,
                         struct epub_work *work)
{
    char *name = work->xhtml.path;
    struct archive_entry entry;

    if (!archive_wake(&epub->archive, epub->path)
        || !find_file(&epub->archive, path_hash, name, &entry))
        return false;
    const char *ending = strrchr(name, '.');
    size_t length = strlen(path);
    copy_text(path + length, ending ? ending : "", size - length);
    int file = io_create(path);
    if (file < 0)
        return false;
    bool complete = archive_extract(&epub->archive, &entry, &work->inflate, write_picture, &file);
    return !io_close(file) && complete;
}
#endif
