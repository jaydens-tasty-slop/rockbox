/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Random changes against the model; saving on cards that are full, bad or
 * without power; encodings, large files and the order of the rows. */
#undef NDEBUG
#include <assert.h>
#include "model.h"
#include "support.h"
#include "../encoding.h"
#include "../note.h"
#include "../rows.h"
#include "../summary.h"
#include "../wrap.h"

#define TEXT_SIZE 20000

static int below(int limit)
{
    return rand() % limit;
}

/* ---- random notes ---- */

static const char *const markdown_lines[] = {
    "- [ ] milk", "- [x] bread", "* [X] eggs", "1. [ ] first", "- [ ]",
    "  - [ ] small one", "\t- [x] tabbed", "    a remark", "Some text", "",
    "# Bakery", "## Deeper", "- a plain point", "- [y] no box", "   ",
    "-[ ] no box either", "- [ ]no", "J\xc3\xb6rg", "#tag", "12) [x] twelve",
};
static const char *const shopper_lines[] = {
    " milk", "!bread", "#Dairy", "eggs", "", "$10", "#", "!", " ",
    "!J\xc3\xb6rg", "$", "$1",
};

static int random_text(char *text, bool is_shopper)
{
    static const char *const ends[] = { "\n", "\r\n", "\r" };
    const char *end = ends[below(10) ? below(2) : 2];
    int count = below(4) ? below(20) : below(100);
    char *to = text;

    if (!below(5))
        to = stpcpy(to, "\xef\xbb\xbf");
    for (int i = 0; i < count; i++) {
        to = stpcpy(to, is_shopper
                        ? shopper_lines[below(ARRAYLEN(shopper_lines))]
                        : markdown_lines[below(ARRAYLEN(markdown_lines))]);
        if (i < count - 1 || below(2))
            to = stpcpy(to, end[0] == '\n' && !below(8) ? "\r\n" : end);
    }
    return to - text;
}

/* ---- changes ---- */

static struct document document;
static struct model model;

static int random_line(void)
{
    int start = document.first;

    for (int i = below(model.count); i > 0; i--)
        start = document_line(&document, start).next;
    return start;
}

static void check_same(void)
{
    static char expected[TEXT_SIZE * 2];
    int size = model_write(&model, expected);

    assert(document.size == size);
    assert(!memcmp(document.text, expected, size));
}

/* One of the changes the model knows. Returns if there was one. */
static bool change_both(void)
{
    static const char *const new_items[] = { "apples", "", "[x]", "- [ ]" };
    const char *words = new_items[below(ARRAYLEN(new_items))];
    int start = random_line(), line = model_line_at(&model, start);
    bool ticked = below(2);
    char text[60];

    switch (below(6)) {
    case 0:
        if (!document_set_ticked(&document, start, ticked))
            return false;
        model_set_ticked(&model, line, ticked);
        return true;
    case 1:
        if (!document_set_all_ticked(&document, ticked))
            return false;
        for (int i = 0; i < model.count; i++)
            model_set_ticked(&model, i, ticked);
        return true;
    case 2:
        assert(document_remove_ticked(&document) ==
               model_remove_ticked(&model));
        return true;
    case 3:
        if (!document_remove(&document, start))
            return false;
        model_remove(&model, line);
        return true;
    case 4:
        if (!below(4))
            start = document.size, line = model.count;
        if (document_insert(&document, start, LINE_ITEM, -1, words) < 0)
            return false;
        snprintf(text, sizeof(text), "%s%s",
                 model.is_shopper ? "!" : "- [ ] ", words);
        model_insert(&model, line, text);
        return true;
    default: {
        int to = below(4) ? random_line() : document.size;
        int moved = document_move(&document, start, to);
        line = model_move(&model, line, model_line_at(&model, to));
        assert(model_line_at(&model, moved) == line);
        return true;
    }
    }
}

/* The others: all but the line itself must stay */
static void change_one_line(void)
{
    static char before[TEXT_SIZE * 2], words[300];
    int start = random_line(), size = document.size;
    struct line line = document_line(&document, start), now;
    bool fits;

    memcpy(before, document.text, size);
    fits = document_set_words(&document, start, "new words");
    if (fits) {
        now = document_line(&document, start);
        assert(document_words(&document, start, words, sizeof(words)));
        assert(!strcmp(words, "new words"));
        assert(line.kind == LINE_BLANK ||
               (now.kind == line.kind && now.is_ticked == line.is_ticked));
        assert(!memcmp(before, document.text, line.start));
        assert(document.size - now.end == size - line.end);
        assert(!memcmp(before + line.end, document.text + now.end,
                       size - line.end));
    } else
        assert(document.size == size && !memcmp(before, document.text, size));
}

static void check_undo(const char *before, int size)
{
    static char after[TEXT_SIZE * 2];
    int size_after = document.size;

    memcpy(after, document.text, size_after);
    if (!document.can_undo)
        return;
    document_undo(&document);
    assert(document.size == size && !memcmp(document.text, before, size));
    if (document.can_undo) {
        document_undo(&document);
        assert(document.size == size_after &&
               !memcmp(document.text, after, size_after));
    } else {
        memcpy(document.text, after, size_after);
        document.size = size_after;
    }
}

static void check_changes(bool is_shopper)
{
    static char text[TEXT_SIZE], before[TEXT_SIZE * 2];
    int size = random_text(text, is_shopper);
    int capacity = size + (below(2) ? below(60) : below(4000));
    char *memory = malloc(capacity + 1);

    memcpy(memory, text, size);
    document_open(&document, memory, capacity, size,
                  is_shopper ? FORMAT_SHOPPER : FORMAT_MARKDOWN);
    model_read(&model, text, size, is_shopper);
    for (int i = 0; i < 30 && model.count > 0; i++) {
        size = document.size;
        memcpy(before, document.text, size);
        document.can_undo = false;
        if (!change_both())
            assert(size == document.size &&
                   !memcmp(before, document.text, size));
        check_same();
        check_undo(before, size);
        if (model.count > 0 && !below(3)) {
            change_one_line();
            model_read(&model, document.text, document.size, is_shopper);
            strcpy(model.line_end, document.line_end);
        }
    }
    free(memory);
}

/* ---- single cases ---- */

static void expect_text(const char *text)
{
    assert(document.size == (int)strlen(text));
    assert(!memcmp(document.text, text, document.size));
}

static void open_text(const char *text, enum note_format format)
{
    static char memory[2000];

    strcpy(memory, text);
    document_open(&document, memory, sizeof(memory), strlen(text), format);
}

static void check_cases(void)
{
    char words[40];

    open_text("- [ ]", FORMAT_MARKDOWN);
    assert(document_set_words(&document, 0, "milk"));
    expect_text("- [ ] milk");

    open_text("one\ntwo\n\nthree", FORMAT_MARKDOWN);
    assert(document_join_above(&document, 4));
    expect_text("one two\n\nthree");
    assert(document_join_above(&document, 9));
    expect_text("one two\nthree");
    assert(document_switch_kind(&document, 8));
    expect_text("one two\n- [ ] three");
    assert(document_switch_kind(&document, 8));
    expect_text("one two\nthree");
    document_undo(&document);
    expect_text("one two\n- [ ] three");

    open_text("  - [ ] a\nb\n", FORMAT_MARKDOWN);
    assert(document_insert(&document, 10, LINE_ITEM, 0, "c") == 10);
    expect_text("  - [ ] a\n  - [ ] c\nb\n");
    assert(document_place_for(&document, LINE_ITEM) == 20);
    assert(document_place_for(&document, LINE_TEXT) == 22);

    open_text(" milk\neggs\n$11\n", FORMAT_SHOPPER);
    assert(document_view(&document).only_wanted);
    assert(document_set_view(&document, (struct shopper_view){ false, false }));
    expect_text(" milk\neggs\n$00\n");
    assert(document_set_words(&document, 6, "ham"));
    expect_text(" milk\n ham\n$00\n");
    assert(document_place_for(&document, LINE_HEADING) == 11);
    assert(document_title(&document, words, sizeof(words)) < 0);

    open_text("\n#  J\xc3\xb6rg \n", FORMAT_MARKDOWN);
    assert(document_title(&document, words, 3) == 1);
    assert(!strcmp(words, "J"));
}

/* ---- rows ---- */

static int measure(const struct document *document, const struct line *line)
{
    return wrap_count(document->text + line->words, line->end - line->words,
                      60);
}

/* Every line has one row or a reason to have none */
static void check_rows(struct rows *rows, enum ticked_place ticked)
{
    struct rows_options options = { ticked, below(2), -1, measure };
    int lines = 0, shown = 0, headings = 0, views = 0, items_seen = 0;
    int open, done;
    struct line line;

    options.title = below(2) ? document_title(&document, (char[40]){ 0 }, 40)
                             : -1;
    rows_build(rows, &document, &options);
    for (int i = document.first; i < document.size; i = line.next) {
        int row = rows_find(rows, i);
        line = document_line(&document, i);
        lines++;
        shown += row >= 0;
        headings += line.kind == LINE_HEADING && row < 0;
        views += line.kind == LINE_VIEW ||
                 (i == options.title && line.kind != LINE_HEADING);
        items_seen += row >= 0 && line.kind == LINE_ITEM;
    }
    document_count_items(&document, &open, &done);
    assert(items_seen + rows->hidden_items == open + done);
    assert(rows->hidden_items == (ticked == TICKED_HIDE ? done : 0));
    if (ticked != TICKED_HIDE)
        assert(shown + headings + views == lines);
}

static void check_random_rows(void)
{
    static char text[TEXT_SIZE], memory[TEXT_SIZE];
    bool is_shopper = below(2);
    int size = random_text(text, is_shopper), capacity = 110;
    struct rows rows = { .list = malloc(capacity * sizeof(struct row)),
                         .capacity = capacity };

    memcpy(memory, text, size);
    document_open(&document, memory, sizeof(memory), size,
                  is_shopper ? FORMAT_SHOPPER : FORMAT_MARKDOWN);
    for (int ticked = 0; ticked < TICKED_PLACES; ticked++)
        check_rows(&rows, ticked);
    free(rows.list);
}

/* Sinks in its own list only, with what is under it */
static void check_sinking(void)
{
    static struct row list[40];
    struct rows rows = { .list = list, .capacity = 40 };
    struct rows_options options = { TICKED_SINK, false, -1, measure };

    open_text("- [x] a\n  b\n- [ ] c\n# d\n- [x] e\n", FORMAT_MARKDOWN);
    rows_build(&rows, &document, &options);
    assert(rows.count == 5);
    assert(list[0].offset == 12 && list[1].offset == 0 &&
           list[2].offset == 8 && list[3].offset == 20 &&
           list[4].offset == 24);
    options.ticked = TICKED_HIDE;
    rows_build(&rows, &document, &options);
    /* the heading over nothing but hidden items goes too; b stays */
    assert(rows.count == 3 && rows.hidden_items == 2 &&
           list[2].type == ROW_HIDDEN);
}

/* ---- the card ---- */

#define PATH NOTES_FOLDER "/list.txt"
static struct note note;
static char memory[6000];

static void expect_file(const char *path, const char *text)
{
    char data[8000];
    long size = read_card_file(path, data, sizeof(data));

    assert(size == (long)strlen(text) && !memcmp(data, text, size));
}

static void open_note(const char *text)
{
    empty_card_folder(NOTES_FOLDER);
    write_card_file(PATH, text, strlen(text));
    note_use_memory(&note, memory, sizeof(memory));
    assert(note_open(&note, PATH));
}

static const char old_text[] = "- [ ] milk\n- [ ] eggs\n";
static const char new_text[] = "- [x] milk\n- [ ] eggs\n";

static bool file_is(const char *text)
{
    char data[200];
    long size = read_card_file(PATH, data, sizeof(data));

    return size == (long)strlen(text) && !memcmp(data, text, size);
}

static void check_full_card(void)
{
    const int all = 200;
    bool was_saved = false;

    for (int room = 0; room <= all; room++) {
        open_note(old_text);
        assert(document_set_ticked(&note.document, 0, true));
        bytes_until_full = room;
        was_saved = note_save(&note) == NOTE_SAVED;
        assert(note_has_changed(&note) == !was_saved);
        bytes_until_full = -1;
        assert(count_card_files(NOTES_FOLDER) == 1);
        assert(file_is(was_saved ? new_text : old_text));
    }
    assert(was_saved);
}

/* `failures` calls fail, then the card works again */
static void check_failing_card(int failures)
{
    enum note_saving saving = NOTE_NOT_SAVED;

    for (int calls = 0; calls < 80; calls++) {
        open_note(old_text);
        assert(document_set_ticked(&note.document, 0, true));
        calls_until_failure = calls;
        failing_calls = failures;
        saving = note_save(&note);
        calls_until_failure = -1;
        assert(ui_file_recover(PATH));
        assert(count_card_files(NOTES_FOLDER) == 1 ||
               saving == NOTE_SAVED_APART);
        assert(file_is(saving == NOTE_SAVED ? new_text : old_text) ||
               (saving == NOTE_NOT_SAVED && file_is(new_text)));
        assert(note_has_changed(&note) == (saving == NOTE_NOT_SAVED));
    }
    assert(saving == NOTE_SAVED);       /* 80 calls are enough for all */
}

/* 40 lines, more than is written at once: ticked in the first `ticked` */
static const char *long_list(int ticked, bool has_last)
{
    static char texts[2][1200];
    static int next;
    char *text = texts[next++ % 2];

    text[0] = '\0';
    for (int i = 0; i < 40; i++)
        strcat(text, i < ticked || (i == 39 && has_last) ? "- [x] a thing\n"
                                                         : "- [ ] a thing\n");
    return text;
}

static bool file_is_long_list(bool has_last)
{
    char data[1200];
    long size = read_card_file(PATH, data, sizeof(data));

    data[MAX(size, 0)] = '\0';
    return !strcmp(data, long_list(0, has_last)) ||
           !strcmp(data, long_list(39, has_last));
}

/* The card stops during a save, after so many calls */
static void half_save(int calls)
{
    int line = strlen("- [ ] a thing\n");

    open_note(long_list(0, false));
    for (int i = 0; i < 39; i++)
        assert(document_set_ticked(&note.document, i * line, true));
    calls_until_failure = calls;
    failing_calls = INT_MAX;
    note_save(&note);
    calls_until_failure = -1;
}

static void tick_last(void)
{
    document_set_ticked(&note.document,
                        note.document.size - strlen("- [ ] a thing\n"), true);
}

/* Then the note goes on, or is opened again on a card that fails once more:
 * never with only some of the changes in it, and saved as if that were all */
static void check_half_saved(void)
{
    for (int calls = 0; calls < 120; calls++) {
        half_save(calls);
        tick_last();
        assert(note_save(&note) == NOTE_SAVED);
        expect_file(PATH, long_list(39, true));
        for (int failures = 0; failures < 9; failures++) {
            bool is_open;

            half_save(calls);
            calls_until_failure = 0;
            failing_calls = failures;
            note_use_memory(&note, memory, sizeof(memory));
            is_open = note_open(&note, PATH);
            calls_until_failure = -1;
            if (!is_open || note.access == NOTE_CARD_FAULT)
                continue;
            tick_last();
            assert(note_save(&note) == NOTE_SAVED);
            assert(file_is_long_list(true));
        }
    }
}

/* The note is shown, but can't be changed */
static void check_folder_fault(void)
{
    char path[MAX_PATH] = PATH;

    open_note(old_text);
    folder_has_fault = true;
    note_use_memory(&note, memory, sizeof(memory));
    assert(note_open(&note, PATH) && note.access == NOTE_CARD_FAULT);
    assert(note_show_part(&note, 0) && note.access == NOTE_CARD_FAULT);
    assert(!card_move_to(path, DELETED_FOLDER));
    folder_has_fault = false;
    expect_file(PATH, old_text);
    assert(note_open(&note, PATH) && note.access == NOTE_CAN_CHANGE);
}

static void check_other_writers(void)
{
    open_note(old_text);
    assert(document_set_ticked(&note.document, 0, true));
    write_card_file(PATH, "from a PC", 9);
    assert(note_save(&note) == NOTE_SAVED_APART);
    expect_file(PATH, "from a PC");
    expect_file(NOTES_FOLDER "/list 2.txt", new_text);
    assert(!strcmp(note.path, NOTES_FOLDER "/list 2.txt"));

    open_note(old_text);
    assert(document_set_ticked(&note.document, 0, true));
    remove_card_file(PATH);
    assert(note_save(&note) == NOTE_SAVED);
    expect_file(PATH, new_text);
}

static void check_new_notes(void)
{
    char path[MAX_PATH] = PATH;

    open_note(old_text);
    assert(note_create(&note, "Trip: a/b?"));
    expect_file(NOTES_FOLDER "/Trip ab.txt", "# Trip: a/b?\n");
    assert(note_create(&note, "Trip: a/b?"));
    expect_file(NOTES_FOLDER "/Trip ab 2.txt", "# Trip: a/b?\n");
    assert(note_create(&note, "..."));
    expect_file(NOTES_FOLDER "/Note.txt", "# ...\n");

    assert(card_move_to(path, DELETED_FOLDER));
    assert(!strcmp(path, DELETED_FOLDER "/list.txt"));
    write_card_file(PATH, "x", 1);
    strcpy(path, PATH);
    assert(card_move_to(path, DELETED_FOLDER));
    assert(!strcmp(path, DELETED_FOLDER "/list 2.txt"));
    empty_card_folder(DELETED_FOLDER);
}

static void check_names(void)
{
    char name[12];

    card_name_from_title(name, sizeof(name), " .J\xc3\xb6rg . ");
    assert(!strcmp(name, "J\xc3\xb6rg"));
    card_name_from_title(name, sizeof(name), "1234567890\xc3\xb6");
    assert(!strcmp(name, "1234567890"));
    card_name_from_title(name, sizeof(name), "123456789\xc3\xb6xyz");
    assert(!strcmp(name, "123456789\xc3\xb6"));
}

static void check_encodings(void)
{
    open_note("J\xf6rg\n- [ ] \xe4\n");
    assert(note.access == NOTE_OLD_ENCODING);
    assert(note_save(&note) == NOTE_SAVED);
    expect_file(PATH, "J\xf6rg\n- [ ] \xe4\n");     /* until it's changed */
    note_accept_encoding(&note);
    assert(document_set_ticked(&note.document, 7, true));
    assert(note_save(&note) == NOTE_SAVED);
    expect_file(PATH, "J\xe2\x83\xb6rg\n- [x] \xe2\x83\xa4\n");

    /* one damaged character in UTF-8 stays as it is */
    open_note("\xc3\xb6\xc3\xb6\xff\n- [ ] a\n");
    assert(note.access == NOTE_CAN_CHANGE);
    assert(encoding_of("a\0b", 3) == ENCODING_NOT_TEXT);
    assert(encoding_of("\xff\xfe" "a", 3) == ENCODING_NOT_TEXT);
}

/* The parts of a large file are all of it, each once */
static void check_parts(int size, int line_length, char letter)
{
    static char text[40000], shown[120000];
    int total = 0;

    for (int i = 0; i < size; i++)
        text[i] = i % line_length == line_length - 1 ? '\n' : letter;
    write_card_file(PATH, text, size);
    note_use_memory(&note, memory, sizeof(memory));
    assert(note_open(&note, PATH));
    for (int part = 0; part < note.parts; part++) {
        assert(note_show_part(&note, part));
        assert(note.access == NOTE_TOO_BIG);
        memcpy(shown + total, note.document.text, note.document.size);
        total += note.document.size;
    }
    if (letter == 'a')
        assert(total == size && !memcmp(text, shown, size));
}

static void check_summary(const char *text, const char *title,
                          const char *preview)
{
    struct summary summary;

    write_card_file(PATH, text, strlen(text));
    assert(summary_read(&summary, PATH));
    assert(!strcmp(summary.title, title));
    assert(!strcmp(summary.preview, preview));
    assert(!summary.is_empty);
}

/* What the list shows of a note. The one line of a long title is all there:
 * the list goes on with it where it is cut off. */
static void check_summaries(void)
{
    static const char *const empty[] = { "", "\n", "\n\n  \n", "\xef\xbb\xbf" };
    static const char long_line[] =
        "Take the small key back to the house by the lake before Sunday";
    struct summary summary;

    for (int i = 0; i < (int)ARRAYLEN(empty); i++) {
        write_card_file(PATH, empty[i], strlen(empty[i]));
        assert(summary_read(&summary, PATH));
        assert(summary.is_empty && !summary.preview[0]);
    }
    check_summary("Call Ann", "Call Ann", "");
    check_summary("Call Ann\n", "Call Ann", "");
    check_summary("Call Ann\r\n\r\n \n\n", "Call Ann", "");
    check_summary(long_line, long_line, "");
    check_summary("# Call Ann", "Call Ann", "");
    check_summary("Call Ann\n\nabout the key\n", "Call Ann", "about the key");
}

int main(void)
{
    set_card();
    wrap_load_font();
    check_cases();
    check_sinking();
    for (int i = 0; i < 60000; i++) {
        check_changes(i % 3 == 0);
        check_random_rows();
    }
    check_full_card();
    check_failing_card(1);
    check_failing_card(2);
    check_failing_card(INT_MAX);
    check_half_saved();
    check_folder_fault();
    check_other_writers();
    check_new_notes();
    check_names();
    check_encodings();
    check_summaries();
    check_parts(30000, 40, 'a');
    check_parts(6001, 7000, 'a');
    check_parts(39999, 39998, 'a');
    check_parts(30000, 3000, '\xe4');
    empty_card_folder(NOTES_FOLDER);
    puts("all as expected");
    return 0;
}
