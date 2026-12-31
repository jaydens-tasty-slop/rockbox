/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "rows.h"

/* Kept free for the rows that are no lines */
#define SPARE_ROWS 4
#define MOST_LINES ((1 << 12) - 1)

/* The heading that was added last goes again if all under it is hidden */
struct section {
    int first_row;              /* of its heading; -1: before any heading */
    bool has_content, has_hidden;
};

struct builder {
    struct rows *rows;
    const struct document *document;
    const struct rows_options *options;
    struct section section;
    bool is_full;
};

static void add_line(struct builder *builder, const struct line *line)
{
    static const uint8_t types[] = {
        [LINE_BLANK] = ROW_BLANK, [LINE_TEXT] = ROW_TEXT,
        [LINE_HEADING] = ROW_HEADING, [LINE_ITEM] = ROW_ITEM,
    };
    struct rows *rows = builder->rows;
    int lines = 1;

    if (rows->count >= rows->capacity - SPARE_ROWS) {
        builder->is_full = true;
        return;
    }
    if (line->kind != LINE_BLANK)
        lines = builder->options->measure(builder->document, line);
    rows->list[rows->count++] = (struct row){
        .offset = line->start, .lines = MIN(lines, MOST_LINES),
        .type = types[line->kind],
    };
    builder->section.has_content |= line->kind == LINE_ITEM ||
                                    line->kind == LINE_TEXT;
}

/* ---- items ---- */

static void hide_item(struct builder *builder)
{
    builder->rows->hidden_items++;
    builder->section.has_hidden = true;
}

/* An item and what is under it */
static void add_block(struct builder *builder, int start, int end)
{
    bool hides = builder->options->ticked == TICKED_HIDE;
    struct line line;

    for (int i = start; i < end; i = line.next) {
        line = document_line(builder->document, i);
        if (hides && line.kind == LINE_ITEM && line.is_ticked)
            hide_item(builder);
        else
            add_line(builder, &line);
    }
}

/* With nothing between them, items are one list. Returns its end. */
static int list_end(const struct document *document, int start)
{
    int end = start;

    while (end < document->size &&
           document_line(document, end).kind == LINE_ITEM)
        end = document_block_end(document, end);
    return end;
}

enum wanted { WANT_OPEN, WANT_TICKED, WANT_ALL };

static void add_items(struct builder *builder, int start, int end,
                      enum wanted wanted)
{
    const struct document *document = builder->document;
    int next;

    for (int i = start; i < end; i = next) {
        bool is_ticked = document_line(document, i).is_ticked;
        next = document_block_end(document, i);
        if (wanted == WANT_ALL || is_ticked == (wanted == WANT_TICKED))
            add_block(builder, i, next);
    }
}

static int add_list(struct builder *builder, int start)
{
    int end = list_end(builder->document, start);

    if (builder->options->ticked == TICKED_SINK) {
        add_items(builder, start, end, WANT_OPEN);
        add_items(builder, start, end, WANT_TICKED);
    } else
        add_items(builder, start, end, WANT_ALL);
    return end;
}

/* ---- headings ---- */

static void end_section(struct builder *builder)
{
    struct section *section = &builder->section;

    if (section->first_row >= 0 && section->has_hidden &&
        !section->has_content)
        builder->rows->count = section->first_row;
}

static void begin_section(struct builder *builder, const struct line *line)
{
    end_section(builder);
    builder->section = (struct section){ .first_row = builder->rows->count };
    if (!builder->options->without_headings)
        add_line(builder, line);
}

/* ---- */

void rows_build(struct rows *rows, const struct document *document,
                const struct rows_options *options)
{
    struct builder builder = {
        .rows = rows, .document = document, .options = options,
        .section = { .first_row = -1 },
    };
    struct line line;
    int next;

    rows->count = rows->hidden_items = 0;
    for (int i = document->first; i < document->size; i = next) {
        line = document_line(document, i);
        next = line.next;
        if (line.kind == LINE_ITEM)
            next = add_list(&builder, i);
        else if (line.kind == LINE_HEADING && line.start != options->title)
            begin_section(&builder, &line);
        else if (line.kind != LINE_VIEW && line.start != options->title)
            add_line(&builder, &line);
    }
    end_section(&builder);
    if (rows->hidden_items)
        rows_add(rows, ROW_HIDDEN);
    if (builder.is_full)
        rows_add(rows, ROW_CUT);
}

void rows_add(struct rows *rows, enum row_type type)
{
    if (rows->count < rows->capacity)
        rows->list[rows->count++] = (struct row){ .lines = 1, .type = type };
}

int rows_find(const struct rows *rows, int offset)
{
    for (int i = 0; i < rows->count; i++)
        if (row_is_line(&rows->list[i]) && rows->list[i].offset == offset)
            return i;
    return -1;
}

void rows_shift(struct rows *rows, int offset, int added)
{
    for (int i = 0; i < rows->count; i++)
        if (row_is_line(&rows->list[i]) && rows->list[i].offset > offset)
            rows->list[i].offset += added;
}
