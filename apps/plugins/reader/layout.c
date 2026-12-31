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
#include "layout.h"
#include "invisible_chars.h"
#include "reader_io.h"
#include "reader_string.h"

#define END_OF_TEXT       LAYOUT_END
#define INDENT_DIVISOR    12        /* of the page width, for one level */

struct paragraph
{
    uint32_t start;
    uint32_t text;                  /* after its header */
    int kind;
    bool continued;
    bool cut_line;                  /* starts within a line */
    int indent;
};

/* ---- Bytes and characters -------------------------------------------------- */

static bool fill_cache(struct layout *layout, uint32_t offset)
{
    /* Going backward, keep what comes before offset; going forward, what
     * comes after. */
    uint32_t start = offset;
    if (offset < layout->cache_start)
        start = offset >= LAYOUT_CACHE_SIZE / 2 ? offset - LAYOUT_CACHE_SIZE / 2 : 0;
    layout->cache_start = start;
    layout->cache_size = 0;
    if (io_seek(layout->file, start) != (off_t)start)
        return false;
    int got = io_read(layout->file, layout->cache, LAYOUT_CACHE_SIZE);
    if (got > 0)
        layout->cache_size = got;
    return offset - start < (uint32_t)layout->cache_size;
}

static int byte_at(struct layout *layout, uint32_t offset)
{
    if (offset >= layout->size)
        return END_OF_TEXT;
    if ((offset < layout->cache_start
         || offset - layout->cache_start >= (uint32_t)layout->cache_size)
        && !fill_cache(layout, offset))
        return END_OF_TEXT;
    return layout->cache[offset - layout->cache_start];
}

/* Reads the character at *offset and moves on. Bad UTF-8 reads as '?'. */
int layout_character(struct layout *layout, uint32_t *offset)
{
    int lead = byte_at(layout, *offset);
    if (lead == END_OF_TEXT)
        return lead;
    ++*offset;
    if (lead < 0x80)
        return lead;
    int more = lead >= 0xf0 ? 3 : lead >= 0xe0 ? 2 : lead >= 0xc0 ? 1 : 0;
    int character = lead & (0x3f >> more);
    if (!more)
        return '?';
    while (more--)
    {
        int byte = byte_at(layout, *offset);
        if (byte == END_OF_TEXT || (byte & 0xc0) != 0x80)
            return '?';
        character = character << 6 | (byte & 0x3f);
        ++*offset;
    }
    return character;
}

int layout_mark_size(int character)
{
    switch (character)
    {
    case FLAT_PARAGRAPH: return FLAT_HEADER_SIZE - 1;
    case FLAT_STYLE:     return 1;
    case FLAT_LINK:      return FLAT_LINK_SIZE;
    default:             return 0;
    }
}

/* Of a mark, too. */
bool layout_is_inside_character(struct layout *layout, uint32_t offset)
{
    int byte = byte_at(layout, offset);
    if (byte != END_OF_TEXT && (byte & 0xc0) == 0x80)
        return true;
    for (int i = 1; i <= FLAT_LINK_SIZE && (uint32_t)i <= offset; i++)
        if (layout_mark_size(byte_at(layout, offset - i)) >= i)
            return true;
    return false;
}

static uint32_t hash_at(struct layout *layout, uint32_t offset)
{
    uint32_t hash = 0;
    for (int i = 0; i < FLAT_HASH_SIZE; i++)
        hash |= (uint32_t)(byte_at(layout, offset + i) & 0x3f) << (6 * i);
    return hash;
}

struct flat_link layout_link(struct layout *layout, uint32_t offset)
{
    return (struct flat_link){ hash_at(layout, offset), hash_at(layout, offset + FLAT_HASH_SIZE) };
}

uint32_t layout_link_before(struct layout *layout, uint32_t offset)
{
    while (offset && byte_at(layout, offset - 1) != FLAT_LINK)
        offset--;
    return offset;
}

/* Chinese and Japanese are written without spaces: a line may end after any
 * character. */
static bool breaks_anywhere(int character)
{
    return (character >= 0x2e80 && character < 0xa4d0)
        || (character >= 0xf900 && character < 0xfb00)
        || (character >= 0xff00 && character < 0xff61)
        || character >= 0x20000;
}

bool layout_is_right_to_left(int character)
{
    return (character >= 0x590 && character < 0x900) || (character >= 0xfb1d && character < 0xfe00)
        || (character >= 0xfe70 && character < 0xff00);
}

/* Closing marks don't start a line. */
static bool stays_with_previous(int character)
{
    switch (character)
    {
    case 0x3001: case 0x3002: case 0x300d: case 0x300f: case 0x3011:
    case 0xff01: case 0xff09: case 0xff0c: case 0xff1a: case 0xff1b: case 0xff1f:
        return true;
    default:
        return false;
    }
}

static bool is_heading(int kind)
{
    return kind == FLAT_HEADING || kind == FLAT_SUBHEADING;
}

bool layout_is_left_out(int character)
{
    return is_invisible_char(character) && character != ZERO_WIDTH_JOINER
        && character != ZERO_WIDTH_NON_JOINER;
}

static int width_of(struct layout *layout, int character, int style)
{
    if (is_invisible_char(character))
        return 0;
    return layout->font.character_width(layout->font.context, character, style);
}

/* ---- Paragraphs ------------------------------------------------------------ */

uint32_t layout_paragraph(struct layout *layout, uint32_t offset)
{
    if (offset >= layout->size)
        offset = layout->size ? layout->size - 1 : 0;
    while (offset && byte_at(layout, offset - 1) != '\n')
        offset--;
    return offset;
}

static bool read_paragraph(struct layout *layout, uint32_t start, struct paragraph *paragraph)
{
    if (byte_at(layout, start) != FLAT_PARAGRAPH)
        return false;
    int kind = byte_at(layout, start + 1), depth = byte_at(layout, start + 2);
    if (kind == END_OF_TEXT || depth == END_OF_TEXT)
        return false;
    depth &= 7;
    paragraph->start = start;
    paragraph->text = start + FLAT_HEADER_SIZE;
    paragraph->kind = kind & FLAT_KIND_MASK;
    paragraph->continued = kind & FLAT_CONTINUED;
    paragraph->cut_line = kind & FLAT_CUT_LINE;
    paragraph->indent = (depth > 4 ? 4 : depth) * layout->width / INDENT_DIVISOR;
    return true;
}

static int first_style(const struct paragraph *paragraph)
{
    return is_heading(paragraph->kind) ? LAYOUT_HEADING | FLAT_BOLD : 0;
}

static bool changes_style(int character)
{
    return character == FLAT_STYLE || character == FLAT_LINK || character == FLAT_LINK_END;
}

/* The style after a mark that ends at offset. */
static int style_after(struct layout *layout, int style, int mark, uint32_t offset)
{
    if (mark == FLAT_LINK)
        return style | LAYOUT_LINK;
    if (mark == FLAT_LINK_END)
        return style & ~LAYOUT_LINK;
    int byte = byte_at(layout, offset);
    int wanted = byte == END_OF_TEXT ? 0 : byte & 3;
    if (style & LAYOUT_HEADING)
        wanted |= FLAT_BOLD;
    return wanted | (style & (LAYOUT_HEADING | LAYOUT_LINK));
}

static int gap_before(struct layout *layout, const struct paragraph *paragraph)
{
    int height = layout->font.line_height(layout->font.context, 0);
    if (paragraph->continued)
        return 0;
    if (is_heading(paragraph->kind))
        return height;
    return paragraph->kind == FLAT_LIST_ITEM ? height / 4 : height / 2;
}

/* ---- Lines ------------------------------------------------------------------ */

/* The last place the line may end, and how the line looks if it does. */
struct line_break
{
    uint32_t end;
    uint32_t next;
    int width;
    int spaces;
    int style;                      /* for the following line */
    bool allowed;                   /* false until there is one */
};

struct line_state
{
    uint32_t offset;
    uint32_t text_end;              /* of the last character: marks may follow */
    int end_style;                  /* there */
    int width;
    int spaces;
    int style;
    bool joined;                    /* the line can't end here */
};

static void note_break(struct line_break *mark, const struct line_state *state, uint32_t next)
{
    mark->end = state->offset;
    mark->next = next;
    mark->width = state->width;
    mark->spaces = state->spaces;
    mark->style = state->style;
    mark->allowed = true;
}

/* Before the marks of the next character, which go with it. */
static void note_break_at_text_end(struct line_break *mark, const struct line_state *state)
{
    note_break(mark, state, state->text_end);
    mark->end = state->text_end;
    mark->style = state->end_style;
}

static void end_line(struct layout_line *line, const struct line_break *mark)
{
    line->end = mark->end;
    line->next = mark->next;
    line->width = mark->width;
    line->spaces = mark->spaces;
}

/* Does the line at offset go on from the one above it, in a text shown as it is? */
static bool is_wrapped(struct layout *layout, const struct paragraph *paragraph, uint32_t offset)
{
    if (paragraph->kind != FLAT_PREFORMATTED)
        return false;
    return offset > paragraph->text ? byte_at(layout, offset - 1) != FLAT_BREAK
                                    : paragraph->cut_line;
}

static void start_line(struct layout *layout, const struct paragraph *paragraph,
                       uint32_t offset, int style, struct layout_line *line)
{
    memset(line, 0, sizeof(*line));
    line->start = offset;
    line->style = style;
    line->kind = paragraph->kind;
    line->wrapped = is_wrapped(layout, paragraph, offset);
    line->x = paragraph->indent + (line->wrapped ? layout->width / LAYOUT_WRAP_DIVISOR : 0);
    line->height = layout->font.line_height(layout->font.context, style & LAYOUT_HEADING)
                 + layout->line_gap;
}

static bool ends_line(int character)
{
    return character == '\n' || character == END_OF_TEXT || character == FLAT_BREAK;
}

/* Ends the line at such a character. Returns the style of the next line, or
 * END_OF_TEXT if this was the paragraph's last. */
static int end_line_at(struct layout *layout, struct layout_line *line,
                       const struct line_state *state, int character, uint32_t next)
{
    struct line_break mark;

    note_break(&mark, state, next);
    end_line(line, &mark);
    if (character != FLAT_BREAK)
        return END_OF_TEXT;
    /* A break just before the paragraph's end isn't an empty line. */
    if (byte_at(layout, next) != '\n')
        return state->style;
    line->next = next + 1;
    return END_OF_TEXT;
}

/* No line ends before these, nor after them. */
static bool joins_words(int character)
{
    return character == WORD_JOINER || character == ZERO_WIDTH_NO_BREAK;
}

static bool is_joined_after(struct layout *layout, uint32_t offset)
{
    int character;

    do
    {
        character = layout_character(layout, &offset);
        offset += layout_mark_size(character);
    } while (changes_style(character));
    return joins_words(character);
}

/* A line may end at a space, or before a Chinese or Japanese character. In a
 * text shown as it is a space only counts near the margin. */
static void note_break_before(struct layout *layout, struct line_break *mark,
                              struct line_state *state, const struct layout_line *line,
                              int available, int character, uint32_t next)
{
    bool as_it_is = line->kind == FLAT_PREFORMATTED;

    if (character == ' ' && (!as_it_is || state->width > available * 3 / 4))
    {
        if (!is_joined_after(layout, next))
            note_break(mark, state, next);
        state->spaces++;
    }
    /* After a space the break there stands: that one leaves the space out. */
    else if (breaks_anywhere(character) && state->text_end > line->start
             && !stays_with_previous(character) && !state->joined
             && !(mark->allowed && mark->next == state->text_end))
        note_break_at_text_end(mark, state);
}

static bool may_break_after(const struct layout_line *line, int character)
{
    return line->kind != FLAT_PREFORMATTED
        && (character == '-' || character == 0x2013 || character == 0x2014
            || character == ZERO_WIDTH_SPACE);
}

/* Sets up the line at offset and finds its end. Returns the style the next
 * line starts with, or END_OF_TEXT if this was the paragraph's last. */
static int break_line(struct layout *layout, const struct paragraph *paragraph,
                      uint32_t offset, int style, struct layout_line *line)
{
    struct line_state state = { offset, offset, style, 0, 0, style, false };
    struct line_break mark = { .allowed = false };

    io_breathe();
    start_line(layout, paragraph, offset, style, line);
    int available = layout->width - line->x;
    for (;;)
    {
        uint32_t next = state.offset;
        int character = layout_character(layout, &next);
        if (ends_line(character))
            return end_line_at(layout, line, &state, character, next);
        if (changes_style(character))
        {
            state.style = style_after(layout, state.style, character, next);
            state.offset = next + layout_mark_size(character);
            continue;
        }
        line->ragged |= layout_is_right_to_left(character);
        int width = width_of(layout, character, state.style);
        note_break_before(layout, &mark, &state, line, available, character, next);
        bool may_hang = character == ' ' && line->kind != FLAT_PREFORMATTED;
        if (!may_hang && state.width + width > available && state.text_end > offset)
        {
            /* A word longer than the line is cut where it stops fitting. */
            if (!mark.allowed)
                note_break_at_text_end(&mark, &state);
            end_line(line, &mark);
            line->stretch = available - line->width;
            return mark.style;
        }
        state.width += width;
        state.offset = state.text_end = next;
        state.end_style = state.style;
        state.joined = joins_words(character);
        if (may_break_after(line, character) && state.width <= available
            && !is_joined_after(layout, next))
            note_break(&mark, &state, next);
    }
}

/* Stretches a full line to the margin, unless that would leave big holes. */
static void align_line(struct layout *layout, struct layout_line *line)
{
    int free_width = layout->width - line->x - line->width;
    bool full = line->stretch > 0;

    line->stretch = 0;
    if (line->kind == FLAT_CENTERED || line->kind == FLAT_HEADING)
        line->x += free_width > 0 ? free_width / 2 : 0;
    else if (full && layout->justify && !line->ragged && line->spaces && line->kind != FLAT_PREFORMATTED
             && line->kind != FLAT_SUBHEADING && free_width * 4 <= layout->width)
        line->stretch = free_width;
}

/* ---- Pages ------------------------------------------------------------------ */

static bool add_line(struct layout *layout, struct layout_page *page,
                     struct layout_line *line, int *y, int gap)
{
    if (!page->line_count)
        gap = 0;
    if (page->line_count == LAYOUT_MAX_LINES
        || (page->line_count && *y + gap + line->height > layout->height))
        return false;
    line->y = *y + gap;
    *y = line->y + line->height;
    align_line(layout, line);
    page->lines[page->line_count++] = *line;
    return true;
}

/* Adds the paragraph's lines from offset on. False when the page is full. */
static bool add_paragraph(struct layout *layout, const struct paragraph *paragraph,
                          uint32_t offset, struct layout_page *page, int *y)
{
    uint32_t at = paragraph->text;
    int style = first_style(paragraph);
    int gap = gap_before(layout, paragraph);

    while (style != END_OF_TEXT)
    {
        struct layout_line line;
        style = break_line(layout, paragraph, at, style, &line);
        at = line.next;
        if (line.next <= offset && line.next < layout->size)
            continue;
        if (!add_line(layout, page, &line, y, gap))
        {
            page->next = line.start == paragraph->text ? paragraph->start : line.start;
            return false;
        }
        gap = 0;
    }
    page->next = at;
    return true;
}

void layout_forward(struct layout *layout, uint32_t offset, struct layout_page *page)
{
    struct paragraph paragraph;
    uint32_t start = layout_paragraph(layout, offset);
    int y = 0;

    page->line_count = 0;
    page->start = page->next = layout->size;
    while (start < layout->size && read_paragraph(layout, start, &paragraph))
    {
        if (!add_paragraph(layout, &paragraph, offset, page, &y))
            break;
        start = page->next;
    }
    if (page->line_count)
    {
        uint32_t text = page->lines[0].start;
        bool at_header = text >= FLAT_HEADER_SIZE
            && byte_at(layout, text - FLAT_HEADER_SIZE) == FLAT_PARAGRAPH
            && layout_paragraph(layout, text) == text - FLAT_HEADER_SIZE;
        page->start = at_header ? text - FLAT_HEADER_SIZE : text;
    }
}

/* The last lines before the end of the wanted page, as a ring. */
struct line_ring
{
    int count;
    uint32_t start[LAYOUT_MAX_LINES];
    int16_t height[LAYOUT_MAX_LINES];
};

static void collect_lines(struct layout *layout, const struct paragraph *paragraph,
                          uint32_t end, struct line_ring *ring)
{
    uint32_t at = paragraph->text;
    int style = first_style(paragraph);

    ring->count = 0;
    while (style != END_OF_TEXT && at < end)
    {
        struct layout_line line;
        int slot = ring->count++ % LAYOUT_MAX_LINES;
        style = break_line(layout, paragraph, at, style, &line);
        ring->start[slot] = at == paragraph->text ? paragraph->start : at;
        ring->height[slot] = line.height;
        at = line.next;
    }
}

bool layout_backward(struct layout *layout, uint32_t offset, struct layout_page *page)
{
    struct paragraph paragraph;
    struct line_ring ring;
    uint32_t end = offset < layout->size ? offset : layout->size;
    uint32_t first = end;
    int height = 0, lines = 0, gap = 0;
    bool full = false;

    while (end && !full)
    {
        if (!read_paragraph(layout, layout_paragraph(layout, end - 1), &paragraph))
            break;
        collect_lines(layout, &paragraph, end, &ring);
        int oldest = ring.count > LAYOUT_MAX_LINES ? ring.count - LAYOUT_MAX_LINES : 0;
        for (int i = ring.count - 1; i >= oldest && !full; i--)
        {
            int slot = i % LAYOUT_MAX_LINES;
            /* The gap is between this line and the one below it. */
            height += ring.height[slot] + gap;
            gap = 0;
            full = (lines && height > layout->height) || lines == LAYOUT_MAX_LINES;
            if (!full)
                first = ring.start[slot];
            lines++;
        }
        gap = gap_before(layout, &paragraph);
        end = paragraph.start;
    }
    if (first >= offset)
        return false;
    layout_forward(layout, first, page);
    return true;
}

/* ---- Drawing helpers -------------------------------------------------------- */

void layout_line_start(const struct layout_line *line, struct layout_cursor *cursor)
{
    cursor->offset = line->start;
    cursor->x = line->x;
    cursor->style = line->style;
    cursor->spaces = 0;
}

/* The pixels added at each space, so that they add up to the whole. */
static int stretch_at(const struct layout_line *line, int space)
{
    if (!line->spaces)
        return 0;
    return line->stretch * (space + 1) / line->spaces - line->stretch * space / line->spaces;
}

/* Adds the character between offset and next to the run. Returns the run's
 * new length. */
static int add_character(struct layout *layout, struct layout_run *run, int length,
                         int character, uint32_t offset, uint32_t next)
{
    const struct layout_font *font = &layout->font;
    const char *stand_in = character >= 0x80 && font->stand_in
                         ? font->stand_in(font->context, character, run->style) : NULL;

    if (stand_in)
        while (*stand_in)
            run->text[length++] = *stand_in++;
    else
        while (offset < next)
            run->text[length++] = byte_at(layout, offset++);
    return length;
}

bool layout_next_run(struct layout *layout, const struct layout_line *line,
                     struct layout_cursor *cursor, struct layout_run *run)
{
    int length = 0;

    run->x = cursor->x;
    run->width = 0;
    run->is_right_to_left = false;
    run->style = cursor->style;
    while (cursor->offset < line->end && length < LAYOUT_RUN_SIZE - LAYOUT_STAND_IN)
    {
        uint32_t next = cursor->offset;
        int character = layout_character(layout, &next);
        if (character == END_OF_TEXT)
            break;
        if (changes_style(character))
        {
            if (length)
                break;
            run->style = cursor->style = style_after(layout, cursor->style, character, next);
            cursor->offset = next + layout_mark_size(character);
            continue;
        }
        int width = width_of(layout, character, cursor->style);
        if (character == ' ' && line->stretch)
        {
            if (length)
                break;
            cursor->x += width + stretch_at(line, cursor->spaces++);
            run->x = cursor->x;
        }
        else if (!layout_is_left_out(character))
        {
            if (!length)
                run->start = cursor->offset;
            length = add_character(layout, run, length, character, cursor->offset, next);
            run->width += width;
            run->is_right_to_left |= layout_is_right_to_left(character);
            cursor->x += width;
        }
        cursor->offset = next;
    }
    run->text[length] = '\0';
    return length > 0;
}

/* ---- Opening ---------------------------------------------------------------- */

bool layout_open(struct layout *layout, const char *flat_path)
{
    layout->file = io_open(flat_path);
    if (layout->file < 0)
        return false;
    layout->size = io_size(layout->file);
    layout->cache_start = 0;
    layout->cache_size = 0;
    return true;
}

void layout_close(struct layout *layout)
{
    io_close(layout->file);
    layout->file = -1;
}
