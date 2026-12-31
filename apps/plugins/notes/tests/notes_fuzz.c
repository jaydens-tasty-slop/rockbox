/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Any bytes as a note, with little memory: it is read, laid out, changed and
 * saved, and a file that can't be changed stays as it was. */
#include "support.h"
#include "../note.h"
#include "../rows.h"
#include "../summary.h"
#include "../wrap.h"

static int measure(const struct document *document, const struct line *line)
{
    return wrap_count(document->text + line->words, line->end - line->words,
                      100);
}

static void look(const struct document *document)
{
    static struct row list[64];
    struct rows rows = { .list = list, .capacity = ARRAYLEN(list) };
    char words[30];

    for (int ticked = 0; ticked < TICKED_PLACES; ticked++) {
        struct rows_options options = {
            ticked, ticked == TICKED_HIDE,
            document_title(document, words, sizeof(words)), measure
        };
        rows_build(&rows, document, &options);
        for (int i = 0; i < rows.count; i++)
            if (row_is_line(&list[i]))
                document_words(document, list[i].offset, words,
                               sizeof(words));
    }
}

static void change(struct document *document, uint8_t what)
{
    int middle = document->first;

    while (middle < document->size / 2)
        middle = document_line(document, middle).next;
    if (middle >= document->size)
        return;
    switch (what % 9) {
    case 0: document_set_ticked(document, middle, what & 128); break;
    case 1: document_set_all_ticked(document, what & 128); break;
    case 2: document_remove_ticked(document); break;
    case 3: document_set_words(document, middle, "words"); break;
    case 4: document_insert(document, middle, LINE_ITEM, middle, "x"); break;
    case 5: document_join_above(document, middle); break;
    case 6: document_switch_kind(document, middle); break;
    case 7: document_move(document, middle, document->first); break;
    case 8: document_move(document, document->first, middle); break;
    }
}

static void check_saved(struct note *note, const uint8_t *data, size_t size)
{
    static char text[70000];
    bool can_change = note->access == NOTE_CAN_CHANGE;

    if (can_change && note_save(note) != NOTE_SAVED)
        abort();
    long found = read_card_file(note->path, text, sizeof(text));
    if (can_change ? found != note->document.size ||
                     memcmp(text, note->document.text, found)
                   : found != (long)size || memcmp(text, data, size))
        abort();
}

/* The first byte says how much memory there is, the second what changes, and
 * the third what kind of file it is */
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static bool is_ready;
    static struct note note;
    struct summary summary;

    if (size < 3)
        return 0;
    if (!is_ready) {
        set_card();
        wrap_load_font();
        is_ready = true;
    }
    int capacity = 64 + data[0] * 40;
    uint8_t what = data[1];
    const char *path = data[2] & 1 ? NOTES_FOLDER "/a.shopper"
                                   : NOTES_FOLDER "/a.txt";
    char *memory = malloc(capacity);

    data += 3;
    size -= 3;
    write_card_file(path, data, size);
    summary_read(&summary, path);
    note_use_memory(&note, memory, capacity);
    if (!note_open(&note, path))
        abort();
    for (int part = 0; part < MIN(note.parts, 50); part++) {
        if (!note_show_part(&note, part))
            abort();
        look(&note.document);
    }
    note_show_part(&note, 0);
    if (note.access == NOTE_CAN_CHANGE) {
        change(&note.document, what);
        look(&note.document);
        document_undo(&note.document);
        look(&note.document);
        document_undo(&note.document);
    }
    check_saved(&note, data, size);
    free(memory);
    return 0;
}
