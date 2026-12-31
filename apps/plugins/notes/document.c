/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "document.h"
#include "lib/ui/ui_utf8.h"

/* The shopping list plugin reads lines into 40 bytes: a mark, the words and
 * a 0 */
#define SHOPPER_WORDS 38
/* The most lines it reads: it drops the rest */
#define SHOPPER_LINES 398

#define MOST_INDENT 16

/* ---- opening ---- */

static bool is_line_end(char c)
{
    return c == '\n' || c == '\r';
}

static void find_line_end(struct document *document)
{
    int end = document_line(document, document->first).end;
    int next = document_line(document, document->first).next;

    rb->strcpy(document->line_end, "\n");
    if (next > end) {
        memcpy(document->line_end, document->text + end, next - end);
        document->line_end[next - end] = '\0';
    }
}

void document_open(struct document *document, char *memory, int capacity,
                   int size, enum note_format format)
{
    memset(document, 0, sizeof(*document));
    document->text = memory;
    document->capacity = MIN(capacity, MOST_TEXT);
    document->size = size;
    document->format = format;
    if (size >= 3 && !rb->memcmp(memory, "\xef\xbb\xbf", 3))
        document->first = 3;
    find_line_end(document);
}

/* ---- looking ---- */

struct line document_line(const struct document *document, int start)
{
    return line_at(document->text, document->size, start, document->format);
}

int document_block_end(const struct document *document, int start)
{
    struct line head = document_line(document, start), line;
    int end = head.next;

    while (end < document->size) {
        line = document_line(document, end);
        if (line.kind == LINE_BLANK || line.indent <= head.indent)
            break;
        end = line.next;
    }
    return end;
}

/* The first line that isn't blank and doesn't belong to the old plugin */
static struct line first_line(const struct document *document)
{
    struct line line = document_line(document, document->first);

    while ((line.kind == LINE_BLANK || line.kind == LINE_VIEW) &&
           line.next < document->size)
        line = document_line(document, line.next);
    return line;
}

int document_title(const struct document *document, char *title, int size)
{
    struct line line = first_line(document);

    title[0] = '\0';
    /* the first line of a .shopper is a category or an item */
    if (document->format == FORMAT_SHOPPER ||
        (line.kind != LINE_TEXT && line.kind != LINE_HEADING))
        return -1;
    document_words(document, line.start, title, size);
    return line.start;
}

void document_count_items(const struct document *document, int *open,
                          int *ticked)
{
    struct line line;

    *open = *ticked = 0;
    for (int i = document->first; i < document->size; i = line.next) {
        line = document_line(document, i);
        if (line.kind == LINE_ITEM)
            ++*(line.is_ticked ? ticked : open);
    }
}

bool document_words(const struct document *document, int start, char *words,
                    int size)
{
    struct line line = document_line(document, start);
    int length = line.end - line.words;
    bool fits = length < size;

    if (!fits)
        length = ui_utf8_cut(document->text + line.words, size - 1);
    memcpy(words, document->text + line.words, length);
    words[length] = '\0';
    return fits;
}

int document_most_words(const struct document *document)
{
    return document->format == FORMAT_SHOPPER ? SHOPPER_WORDS : INT_MAX;
}

/* ---- one change ---- */

/* What undo needs is at the very end of the memory */
static char *removed_bytes(const struct document *document)
{
    return document->text + document->capacity -
           document->last_change.removed;
}

/* Keep the bytes that are about to go, if there is room for them both
 * before and after the change */
static void remember(struct document *document, int offset, int removed,
                     int added)
{
    int largest = MAX(document->size, document->size - removed + added);

    document->last_change = (struct change){ offset, removed, added };
    document->can_undo = largest + removed <= document->capacity;
    document->undo_is_redo = false;
    if (document->can_undo)
        memcpy(removed_bytes(document), document->text + offset, removed);
    document->version++;
}

/* Take `removed` bytes out at `offset` and make room for `added`, which the
 * caller writes. NULL: there is no room. */
static char *replace_bytes(struct document *document, int offset,
                           int removed, int added)
{
    char *place = document->text + offset;
    int after = document->size - offset - removed;

    if (document->size - removed + added > document->capacity)
        return NULL;
    remember(document, offset, removed, added);
    memmove(place + added, place + removed, after);
    document->size += added - removed;
    return place;
}

static bool replace(struct document *document, int offset, int removed,
                    const char *text)
{
    int added = rb->strlen(text);
    char *place = replace_bytes(document, offset, removed, added);

    if (place)
        memcpy(place, text, added);
    return place != NULL;
}

void document_undo(struct document *document)
{
    struct change change = document->last_change;
    char *place = document->text + change.offset, *kept, *swapped;
    int after = document->size - change.offset - change.added;
    int largest = MAX(document->size,
                      document->size + change.removed - change.added);
    bool can_redo = largest + change.removed + change.added <=
                    document->capacity;

    if (!document->can_undo)
        return;
    kept = removed_bytes(document);
    swapped = can_redo ? kept - change.added : NULL;
    if (can_redo)
        memcpy(swapped, place, change.added);
    memmove(place + change.removed, place + change.added, after);
    memcpy(place, kept, change.removed);
    document->size += change.removed - change.added;
    document->last_change = (struct change){ change.offset, change.added,
                                             change.removed };
    if (can_redo)
        memmove(removed_bytes(document), swapped, change.added);
    document->can_undo = can_redo;
    document->undo_is_redo = !document->undo_is_redo;
    document->version++;
}

/* ---- ticks ---- */

bool document_set_ticked(struct document *document, int start, bool ticked)
{
    struct line line = document_line(document, start);
    char mark[2] = { line_mark(document->format, ticked), '\0' };
    bool has_mark = line.mark >= 0;

    if (line.kind != LINE_ITEM || line.is_ticked == ticked)
        return true;
    return replace(document, has_mark ? line.mark : line.start,
                   has_mark ? 1 : 0, mark);
}

/* From the first item to the end of the last one. An item without a mark
 * counts as ticked, and needs one to be open. */
static struct change span_of_items(const struct document *document,
                                   bool ticked)
{
    struct change span = { -1, 0, 0 };
    struct line line;
    int end = 0, without_mark = 0;

    for (int i = document->first; i < document->size; i = line.next) {
        line = document_line(document, i);
        if (line.kind != LINE_ITEM)
            continue;
        if (span.offset < 0)
            span.offset = line.start;
        end = line.next;
        without_mark += line.mark < 0 && !ticked;
    }
    span.removed = end - span.offset;
    span.added = span.removed + without_mark;
    return span;
}

bool document_set_all_ticked(struct document *document, bool ticked)
{
    struct change span = span_of_items(document, ticked);
    char mark = line_mark(document->format, ticked);
    int growth = span.added - span.removed;
    char *to = document->text + span.offset;
    struct line line;

    if (span.offset < 0)
        return true;
    if (document->size + growth > document->capacity)
        return false;
    remember(document, span.offset, span.removed, span.added);

    /* all moves up to make room, and comes back line by line */
    memmove(to + growth, to, document->size - span.offset);
    document->size += growth;
    for (int i = span.offset + growth; i < span.offset + span.added;
         i = line.next) {
        line = document_line(document, i);
        if (line.kind == LINE_ITEM && line.is_ticked != ticked) {
            if (line.mark < 0)
                *to++ = mark;
            else
                document->text[line.mark] = mark;
        }
        memmove(to, document->text + i, line.next - i);
        to += line.next - i;
    }
    return true;
}

static bool has_open_item(const struct document *document, int start, int end)
{
    struct line line;

    for (int i = start; i < end; i = line.next) {
        line = document_line(document, i);
        if (line.kind == LINE_ITEM && !line.is_ticked)
            return true;
    }
    return false;
}

/* The end of the block if it is done with; else 0 */
static int done_block_end(const struct document *document, int start)
{
    struct line line = document_line(document, start);
    int end = document_block_end(document, start);

    if (line.kind != LINE_ITEM || !line.is_ticked ||
        has_open_item(document, start, end))
        return 0;
    return end;
}

static int count_items(const struct document *document, int start, int end)
{
    struct line line;
    int count = 0;

    for (int i = start; i < end; i = line.next) {
        line = document_line(document, i);
        count += line.kind == LINE_ITEM;
    }
    return count;
}

/* From the first block that is done with to the end of the last; `added` is
 * what stays in between */
static struct change span_of_done(const struct document *document)
{
    struct change span = { -1, 0, 0 };
    int last_end = 0, gone = 0, next;

    for (int i = document->first; i < document->size; i = next) {
        int end = done_block_end(document, i);
        next = end ? end : document_line(document, i).next;
        if (!end)
            continue;
        if (span.offset < 0)
            span.offset = i;
        last_end = end;
        gone += end - i;
    }
    span.removed = last_end - span.offset;
    span.added = span.removed - gone;
    return span;
}

int document_remove_ticked(struct document *document)
{
    struct change span = span_of_done(document);
    int end = span.offset + span.removed, to = span.offset, count = 0, next;

    if (span.offset < 0)
        return 0;
    remember(document, span.offset, span.removed, span.added);
    for (int i = span.offset; i < end; i = next) {
        int done_end = done_block_end(document, i);
        next = done_end ? done_end : document_line(document, i).next;
        if (done_end) {
            count += count_items(document, i, done_end);
            continue;
        }
        memmove(document->text + to, document->text + i, next - i);
        to += next - i;
    }
    memmove(document->text + to, document->text + end, document->size - end);
    document->size -= end - to;
    return count;
}

/* ---- lines ---- */

bool document_set_words(struct document *document, int start,
                        const char *words)
{
    struct line line = document_line(document, start);
    int length = rb->strlen(words);
    const char *before = "";
    char *place;

    if (line.mark < 0 && line.kind == LINE_ITEM)
        before = " ";                   /* its state, now written out */
    else if (line.kind == LINE_ITEM && document->text[line.words - 1] == ']')
        before = " ";                   /* "- [ ]" had no words */
    else if (line.kind == LINE_HEADING && line.words == line.end &&
             document->format == FORMAT_MARKDOWN &&
             document->text[line.words - 1] == '#')
        before = " ";
    place = replace_bytes(document, line.words, line.end - line.words,
                          rb->strlen(before) + length);
    if (!place)
        return false;
    memcpy(place, before, rb->strlen(before));
    memcpy(place + rb->strlen(before), words, length);
    return true;
}

static void copy_indent(const struct document *document, int like,
                        char indent[MOST_INDENT + 1])
{
    int length = 0;

    if (like >= 0 && document->format == FORMAT_MARKDOWN)
        while (length < MOST_INDENT && like + length < document->size &&
               (document->text[like + length] == ' ' ||
                document->text[like + length] == '\t')) {
            indent[length] = document->text[like + length];
            length++;
        }
    indent[length] = '\0';
}

/* The last line may have no line end: it gets one before a line is added */
static bool lacks_line_end(const struct document *document)
{
    return document->size > document->first &&
           !is_line_end(document->text[document->size - 1]);
}

static bool is_too_long_for_old_plugin(const struct document *document)
{
    int lines = 0;

    if (document->format != FORMAT_SHOPPER)
        return false;
    for (int i = document->first; i < document->size; lines++)
        i = document_line(document, i).next;
    return lines >= SHOPPER_LINES;
}

int document_insert(struct document *document, int at, enum line_kind kind,
                    int like, const char *words)
{
    char indent[MOST_INDENT + 1];
    bool is_after_last = at == document->size && lacks_line_end(document);
    const char *end = document->line_end;
    const char *parts[] = {
        is_after_last ? end : "", indent, line_prefix(document->format, kind),
        words, is_after_last ? "" : end,
    };
    int length = 0;
    char *place;

    copy_indent(document, like, indent);
    for (unsigned i = 0; i < ARRAYLEN(parts); i++)
        length += rb->strlen(parts[i]);
    if (is_too_long_for_old_plugin(document))
        return -1;
    place = replace_bytes(document, at, 0, length);
    if (!place)
        return -1;
    for (unsigned i = 0; i < ARRAYLEN(parts); i++) {
        memcpy(place, parts[i], rb->strlen(parts[i]));
        place += rb->strlen(parts[i]);
    }
    return at + rb->strlen(parts[0]);
}

int document_place_for(const struct document *document, enum line_kind kind)
{
    int place = -1, end = document->first;
    struct line line;

    for (int i = document->first; i < document->size; i = line.next) {
        line = document_line(document, i);
        if (line.kind != LINE_VIEW)
            end = line.next;
        if (kind == LINE_ITEM && line.kind == LINE_ITEM)
            place = document_block_end(document, i);
    }
    return place >= 0 ? place : end;
}

bool document_remove(struct document *document, int start)
{
    struct line line = document_line(document, start);

    return replace(document, start, line.next - start, "");
}

/* Where the line before `start` starts */
static int line_above(const struct document *document, int start)
{
    int above = document->first, next;

    for (int i = document->first; i < start; i = next) {
        above = i;
        next = document_line(document, i).next;
    }
    return above;
}

bool document_join_above(struct document *document, int start)
{
    struct line line = document_line(document, start);
    struct line above;

    if (start <= document->first)
        return true;
    above = document_line(document, line_above(document, start));
    if (above.kind == LINE_BLANK)
        return document_remove(document, above.start);
    return replace(document, above.end, line.words - above.end, " ");
}

bool document_switch_kind(struct document *document, int start)
{
    struct line line = document_line(document, start);

    if (document->format == FORMAT_SHOPPER)
        return true;                    /* it has no texts */
    if (line.kind == LINE_TEXT)
        return replace(document, line.words, 0,
                       line_prefix(document->format, LINE_ITEM));
    if (line.kind != LINE_ITEM)
        return true;
    while (document->text[start] == ' ' || document->text[start] == '\t')
        start++;
    return replace(document, start, line.words - start, "");
}

/* ---- moving ---- */

static void reverse(char *text, int length)
{
    for (int i = 0; i < length / 2; i++) {
        char c = text[i];
        text[i] = text[length - 1 - i];
        text[length - 1 - i] = c;
    }
}

/* The lines from `start` to `middle` and those from there to `end` change
 * places. A last line without a line end takes the one before it, so that
 * the text's end stays as it was; returns the size of what it took. */
static int swap_lines(struct document *document, int start, int middle,
                       int end)
{
    char *text = document->text;
    int first_end = middle;

    if (end == document->size && lacks_line_end(document)) {
        first_end--;
        if (first_end > start && text[first_end] == '\n' &&
            text[first_end - 1] == '\r')
            first_end--;
    }
    reverse(text + start, first_end - start);
    reverse(text + first_end, middle - first_end);
    reverse(text + middle, end - middle);
    reverse(text + start, end - start);
    return middle - first_end;
}

int document_move(struct document *document, int start, int to)
{
    int end = document_block_end(document, start);
    int length = end - start;

    if (to >= start && to <= end)
        return start;
    if (to < start) {
        remember(document, to, end - to, end - to);
        swap_lines(document, to, start, end);
        return to;
    }
    remember(document, start, to - start, to - start);
    return to - length + swap_lines(document, start, end, to);
}

/* ---- the old plugin's view ---- */

static struct line view_line(const struct document *document)
{
    struct line line = { .kind = LINE_BLANK };

    for (int i = document->first; i < document->size; i = line.next) {
        line = document_line(document, i);
        if (line.kind == LINE_VIEW)
            break;
    }
    return line;
}

struct shopper_view document_view(const struct document *document)
{
    struct shopper_view view = { .only_wanted = false, .categories = true };
    struct line line = view_line(document);
    int length = line.end - line.words;

    if (line.kind == LINE_VIEW && length >= 1)
        view.only_wanted = document->text[line.words] == '1';
    if (line.kind == LINE_VIEW && length >= 2)
        view.categories = document->text[line.words + 1] != '0';
    return view;
}

bool document_set_view(struct document *document, struct shopper_view view)
{
    char digits[3] = { view.only_wanted ? '1' : '0',
                       view.categories ? '1' : '0', '\0' };
    char text[4];
    struct line line = view_line(document);

    if (line.kind == LINE_VIEW)
        return replace(document, line.words, MIN(line.end - line.words, 2),
                       digits);
    rb->snprintf(text, sizeof(text), "$%s", digits);
    return document_insert(document, document->size, LINE_TEXT, -1, text) >= 0;
}
