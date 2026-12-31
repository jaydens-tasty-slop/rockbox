/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <assert.h>
#include <regex.h>
#include "model.h"

/* ---- reading and writing ---- */

void model_read(struct model *model, const char *text, int size,
                bool is_shopper)
{
    int i = 0;

    memset(model, 0, sizeof(*model));
    model->is_shopper = is_shopper;
    model->has_bom = size >= 3 && !memcmp(text, "\xef\xbb\xbf", 3);
    i = model->has_bom ? 3 : 0;
    while (i < size) {
        struct model_line *line = &model->lines[model->count++];
        int length = 0;
        assert(model->count < MODEL_LINES);
        while (i < size && text[i] != '\n' && text[i] != '\r') {
            assert(length < (int)sizeof(line->words) - 1);
            line->words[length++] = text[i++];
        }
        if (i + 1 < size && text[i] == '\r' && text[i + 1] == '\n') {
            strcpy(line->end, "\r\n");
            i += 2;
        } else if (i < size)
            line->end[0] = text[i++];
    }
    strcpy(model->line_end, model->count && model->lines[0].end[0]
                            ? model->lines[0].end : "\n");
}

static int line_size(const struct model_line *line)
{
    return strlen(line->words) + strlen(line->end);
}

int model_write(const struct model *model, char *text)
{
    char *to = text;

    if (model->has_bom)
        to = stpcpy(to, "\xef\xbb\xbf");
    for (int i = 0; i < model->count; i++)
        to = stpcpy(stpcpy(to, model->lines[i].words), model->lines[i].end);
    return to - text;
}

int model_line_at(const struct model *model, int offset)
{
    int place = model->has_bom ? 3 : 0;

    for (int i = 0; i < model->count; i++) {
        if (place == offset)
            return i;
        place += line_size(&model->lines[i]);
    }
    assert(place == offset);
    return model->count;
}

/* ---- what lines are ---- */

/* Where the mark is, or -1 */
static int find_mark(const struct model *model, int line)
{
    static regex_t item;
    static bool is_compiled;
    const char *words = model->lines[line].words;
    regmatch_t match[2];

    if (!is_compiled)
        assert(!regcomp(&item, "^[ \t]*([-*+]|[0-9]+[.)])[ \t]+\\[[ xX]\\]"
                               "([ \t]|$)", REG_EXTENDED));
    is_compiled = true;
    if (model->is_shopper)
        return words[0] == '!' || words[0] == ' ' ? 0 : -1;
    if (regexec(&item, words, 1, match, 0))
        return -1;
    return strchr(words, '[') - words + 1;
}

bool model_is_item(const struct model *model, int line)
{
    char first = model->lines[line].words[0];

    if (model->is_shopper)
        return first && first != '#' && first != '$';
    return find_mark(model, line) >= 0;
}

bool model_is_ticked(const struct model *model, int line)
{
    int mark = find_mark(model, line);

    if (model->is_shopper)
        return model_is_item(model, line) &&
               model->lines[line].words[0] != '!';
    return mark >= 0 && model->lines[line].words[mark] != ' ';
}

static int indent_of(const struct model *model, int line)
{
    int columns = 0;

    if (model->is_shopper)
        return 0;
    for (const char *c = model->lines[line].words; *c == ' ' || *c == '\t';
         c++)
        columns += *c == '\t' ? 4 : 1;
    return columns;
}

static bool is_blank(const struct model *model, int line)
{
    const char *words = model->lines[line].words;

    return words[strspn(words, model->is_shopper ? "" : " \t")] == '\0';
}

int model_block_end(const struct model *model, int line)
{
    int end = line + 1;

    while (end < model->count && !is_blank(model, end) &&
           indent_of(model, end) > indent_of(model, line))
        end++;
    return end;
}

/* ---- changes ---- */

void model_set_ticked(struct model *model, int line, bool ticked)
{
    char *words = model->lines[line].words;
    int mark = find_mark(model, line);

    if (!model_is_item(model, line) || model_is_ticked(model, line) == ticked)
        return;
    if (mark < 0) {
        memmove(words + 1, words, strlen(words) + 1);
        mark = 0;
    }
    words[mark] = model->is_shopper ? (ticked ? ' ' : '!')
                                    : (ticked ? 'x' : ' ');
}

void model_remove(struct model *model, int line)
{
    model->count--;
    memmove(&model->lines[line], &model->lines[line + 1],
            (model->count - line) * sizeof(model->lines[0]));
}

int model_remove_ticked(struct model *model)
{
    int removed = 0;

    for (int i = 0; i < model->count; ) {
        int end = model_block_end(model, i);
        bool goes = model_is_ticked(model, i);
        for (int k = i; k < end; k++)
            goes = goes && !(model_is_item(model, k) &&
                             !model_is_ticked(model, k));
        if (!goes) {
            i++;
            continue;
        }
        for (int k = i; k < end; k++) {
            removed += model_is_item(model, i);
            model_remove(model, i);
        }
    }
    return removed;
}

void model_insert(struct model *model, int before, const char *words)
{
    static struct model_line line;
    int last = model->count - 1;

    snprintf(line.words, sizeof(line.words), "%s", words);
    strcpy(line.end, model->line_end);
    if (before == model->count && model->count && !model->lines[last].end[0]) {
        strcpy(model->lines[last].end, line.end);
        line.end[0] = '\0';
    }
    memmove(&model->lines[before + 1], &model->lines[before],
            (model->count - before) * sizeof(line));
    model->lines[before] = line;
    model->count++;
}

/* The ends of the lines go with them, but a last line without one leaves the
 * last line without one */
int model_move(struct model *model, int line, int to)
{
    static struct model before;
    int end = model_block_end(model, line), count = end - line, i = 0;
    int others_from = MIN(line, to), others_to = MAX(end, to);
    int last = model->count - 1;
    bool lacks_end = !model->lines[last].end[0] && others_to == model->count;
    int new_line = to < line ? to : to - count;

    if (to >= line && to <= end)
        return line;
    before = *model;
    i = others_from;
    if (to < line)
        for (int k = line; k < end; k++)
            model->lines[i++] = before.lines[k];
    for (int k = others_from; k < others_to; k++)
        if (k < line || k >= end)
            model->lines[i++] = before.lines[k];
    if (to > line)
        for (int k = line; k < end; k++)
            model->lines[i++] = before.lines[k];
    if (lacks_end)
        for (int k = others_from; k < last; k++)
            if (!model->lines[k].end[0]) {
                strcpy(model->lines[k].end, model->lines[last].end);
                model->lines[last].end[0] = '\0';
            }
    /* a blank line without its end is nothing */
    if (!model->lines[last].words[0] && !model->lines[last].end[0])
        model->count--;
    return new_line;
}
