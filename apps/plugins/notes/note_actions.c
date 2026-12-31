/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "note_actions.h"
#include "page.h"
#include "pins.h"
#include "state.h"

#define WORDS_SIZE 1024

/* For the keyboard: too large for the stack */
static char words[WORDS_SIZE];

/* true: it was done, else there was no room */
static bool finish(bool done, int show)
{
    if (!done) {
        ui_toast(ui_tr(UI_SMALL ? NOTES_FULL_SHORT : NOTES_FULL));
        return false;
    }
    page_update(show);
    notes_changed();
    return true;
}

static int words_size(void)
{
    return MIN(document_most_words(&note.document), WORDS_SIZE - 1) + 1;
}

/* ---- adding ---- */

static enum line_kind kind_to_add = LINE_BLANK;     /* not known */

void note_set_kind_to_add(enum line_kind kind)
{
    kind_to_add = kind;
}

enum line_kind note_kind_to_add(void)
{
    int open, ticked;

    if (note.document.format == FORMAT_SHOPPER)
        return LINE_ITEM;
    document_count_items(&note.document, &open, &ticked);
    if (open + ticked > 0)
        return LINE_ITEM;
    if (kind_to_add != LINE_BLANK)
        return kind_to_add;
    /* only a title so far: it may become either */
    return document_line(&note.document, note.document.first).next <
           note.document.size ? LINE_TEXT : LINE_ITEM;
}

static void say_how_adding_ends(void)
{
    if (state.knows_adding)
        return;
    state.knows_adding = true;
    ui_splash(2 * HZ, ui_tr(NOTES_ADDING_ENDS));
}

/* The first at `place`, indented as the line at `like` */
static void add_lines_at(enum line_kind kind, int place, int like)
{
    say_how_adding_ends();
    for (;;) {
        words[0] = '\0';
        if (!notes_ask(words, words_size()) || !words[0])
            return;
        int start = document_insert(&note.document, place, kind, like, words);
        if (!finish(start >= 0, start))
            return;
        place = document_line(&note.document, start).next;
        if (like >= 0)
            like = start;
    }
}

void note_add_lines(enum line_kind kind)
{
    if (notes_may_change())
        add_lines_at(kind, document_place_for(&note.document, kind), -1);
}

/* ---- a row ---- */

static int offset_of(int row)
{
    return page_row(row)->offset;
}

static void edit(int row)
{
    int start = offset_of(row);

    if (!notes_may_change())
        return;
    start = offset_of(row);
    if (!document_words(&note.document, start, words, sizeof(words))) {
        ui_toast(ui_tr(UI_SMALL ? NOTES_LINE_TOO_LONG_SHORT
                                : NOTES_LINE_TOO_LONG));
        return;
    }
    if (!notes_ask(words, MAX(words_size(), (int)rb->strlen(words) + 1)))
        return;
    if (words[0])
        finish(document_set_words(&note.document, start, words), start);
    else
        finish(document_remove(&note.document, start), -1);
}

static void tick(int row)
{
    bool is_ticked = document_line(&note.document, offset_of(row)).is_ticked;

    if (!notes_may_change())
        return;
    if (page_tick_item(row, !is_ticked))
        notes_changed();
}

void row_activate(int row)
{
    switch (page_row(row)->type) {
    case ROW_ITEM:
        tick(row);
        break;
    case ROW_TEXT:
    case ROW_HEADING:
        edit(row);
        break;
    case ROW_ADD:
        note_add_lines(note_kind_to_add());
        break;
    case ROW_HIDDEN:
        page_reveal_hidden(page_hidden_items() > 0);
        break;
    case ROW_LATER:
        notes_show_part(note.part + 1);
        break;
    case ROW_EARLIER:
        notes_show_part(note.part - 1);
        break;
    default:
        break;
    }
}

static void add_below(int row)
{
    struct line line = document_line(&note.document, offset_of(row));
    bool is_item = line.kind == LINE_ITEM;

    /* under a heading comes what the note is made of */
    add_lines_at(line.kind == LINE_HEADING ? note_kind_to_add() : line.kind,
                 is_item ? document_block_end(&note.document, line.start)
                         : line.next,
                 line.kind == LINE_HEADING ? -1 : line.start);
}

static void switch_kind(int row)
{
    finish(document_switch_kind(&note.document, offset_of(row)),
           offset_of(row));
}

static void join_above(int row)
{
    finish(document_join_above(&note.document, offset_of(row)), -1);
}

static void delete_row(int row)
{
    finish(document_remove(&note.document, offset_of(row)), -1);
    ui_toast(ui_tr(NOTES_ROW_DELETED));
}

/* ---- options of a row ---- */

enum { FOR_ITEM = 1, FOR_TEXT = 2, FOR_HEADING = 4, NOT_IN_SHOPPER = 8,
       FOR_ALL = FOR_ITEM | FOR_TEXT | FOR_HEADING };

static const struct {
    ui_text_id name;
    int rows;
    void (*run)(int row);
} row_choices[] = {
    { UI_CHANGE, FOR_ALL, edit },
    { LANG_MOVE, FOR_ALL, page_move_begin },
    { NOTES_ADD_BELOW, FOR_ALL, add_below },
    { NOTES_MAKE_TEXT, FOR_ITEM | NOT_IN_SHOPPER, switch_kind },
    { NOTES_MAKE_ITEM, FOR_TEXT | NOT_IN_SHOPPER, switch_kind },
    { NOTES_JOIN_ABOVE, FOR_TEXT | NOT_IN_SHOPPER, join_above },
    { LANG_DELETE, FOR_ALL, delete_row },
};

static int row_kind(int row)
{
    switch (page_row(row)->type) {
    case ROW_ITEM:
        return FOR_ITEM;
    case ROW_TEXT:
        return FOR_TEXT;
    case ROW_HEADING:
        return FOR_HEADING;
    default:
        return 0;
    }
}

void row_options(int row)
{
    const char *names[ARRAYLEN(row_choices)];
    uint8_t choices[ARRAYLEN(row_choices)];
    char title[40];
    int count = 0, chosen;
    bool is_shopper = note.document.format == FORMAT_SHOPPER;

    if (!row_kind(row)) {
        row_activate(row);
        return;
    }
    if (!notes_may_change())
        return;
    for (unsigned i = 0; i < ARRAYLEN(row_choices); i++) {
        if (!(row_choices[i].rows & row_kind(row)) ||
            (is_shopper && (row_choices[i].rows & NOT_IN_SHOPPER)))
            continue;
        choices[count] = i;
        names[count++] = ui_tr(row_choices[i].name);
    }
    document_words(&note.document, offset_of(row), title, sizeof(title));
    notes_save();
    chosen = ui_choose(title, names, count, -1);
    if (chosen >= 0)
        row_choices[choices[chosen]].run(row);
}

/* ---- the note ---- */

void note_undo(void)
{
    if (!note.document.can_undo)
        return;
    document_undo(&note.document);
    finish(true, -1);
    ui_toast(ui_tr(note.document.undo_is_redo ? NOTES_TAKEN_BACK
                                              : NOTES_DONE_AGAIN));
}

static void add_item(void)
{
    note_add_lines(LINE_ITEM);
}

static void add_text(void)
{
    note_add_lines(LINE_TEXT);
}

static void add_heading(void)
{
    note_add_lines(LINE_HEADING);
}

static void choose_ticked_place(void)
{
    static const ui_text_id ids[TICKED_PLACES] = {
        [TICKED_SINK] = NOTES_TICKED_SINK, [TICKED_STAY] = NOTES_TICKED_STAY,
        [TICKED_HIDE] = NOTES_TICKED_HIDE,
    };
    const char *names[TICKED_PLACES];
    int chosen;

    ui_tr_all(names, ids, TICKED_PLACES);
    chosen = ui_choose(ui_tr(NOTES_TICKED_ITEMS), names, TICKED_PLACES,
                       notes_ticked_place());
    if (chosen < 0)
        return;
    notes_set_ticked_place(chosen);
    page_reveal_hidden(false);
}

static void say_how_many_deleted(int count)
{
    char text[64];                      /* as much as a toast holds */
    int plural = count && note.document.can_undo ? NOTES_GONE_CAN_UNDO
                                                 : NOTES_GONE;

    rb->snprintf(text, sizeof(text), ui_plural(plural, count), count);
    ui_toast(text);
}

/* A shopping list that the old plugin uses too is mostly ticked: deleting
 * that is no daily matter */
static void delete_ticked(void)
{
    int count;

    if (!notes_may_change() ||
        (note.document.format == FORMAT_SHOPPER &&
         !ui_confirm(ui_tr(NOTES_DELETE_TICKED_ASK))))
        return;
    count = document_remove_ticked(&note.document);
    if (count)
        finish(true, -1);
    say_how_many_deleted(count);
}

static void set_all_ticked(bool ticked)
{
    if (notes_may_change())
        finish(document_set_all_ticked(&note.document, ticked), -1);
}

static void untick_all(void)
{
    set_all_ticked(false);
}

static void tick_all(void)
{
    set_all_ticked(true);
}

static void switch_categories(void)
{
    struct shopper_view view = document_view(&note.document);

    view.categories = !view.categories;
    if (notes_may_change())
        finish(document_set_view(&note.document, view), -1);
}

static void find(void)
{
    static char wanted[32];
    int row = MAX(page_focused_row(), 0), count = page_row_count();

    if (!notes_ask(wanted, sizeof(wanted)) || !wanted[0])
        return;
    for (int i = 1; i <= count; i++) {
        int next = (row + i) % count;
        if (!row_is_line(page_row(next)))
            continue;
        document_words(&note.document, offset_of(next), words, sizeof(words));
        if (rb->strcasestr(words, wanted)) {
            ui_set_focus(ID_ROWS + next);
            page_show_row(next);
            page_mark_found(next);
            return;
        }
    }
    ui_toast(ui_tr(NOTES_NOT_FOUND));
}

static void edit_title(void)
{
    char title[2];
    int start = document_title(&note.document, title, sizeof(title));

    if (!notes_may_change())
        return;
    if (!document_words(&note.document, start, words, sizeof(words)) ||
        !notes_ask(words, sizeof(words)) || !words[0])
        return;
    finish(document_set_words(&note.document, start, words), -1);
}

static void switch_pin(void)
{
    bool is_pinned = pins_has(path_name(note.path));

    if (!pins_set(path_name(note.path), !is_pinned))
        ui_toast(NOT_SAVED_TEXT);
    else
        ui_toast(ui_tr(is_pinned ? NOTES_UNPINNED : NOTES_PINNED));
}

static void delete_note(void)
{
    if (!ui_confirm(ui_tr(NOTES_DELETE_NOTE_ASK)))
        return;
    if (!notes_save() &&
        !ui_confirm(ui_tr(NOTES_DELETE_UNSAVED_ASK)))
        return;
    if (!card_move_to(note.path, DELETED_FOLDER)) {
        ui_toast(ui_tr(NOTES_NOT_MOVED));
        return;
    }
    ui_pop();
    ui_toast(ui_tr(NOTES_IN_DELETED));
}

/* ---- the note's menu ---- */

static bool may_edit(void)
{
    return page_can_move();
}

static bool has_undo(void)
{
    return note.document.can_undo && !note.document.undo_is_redo;
}

static bool has_redo(void)
{
    return note.document.can_undo && note.document.undo_is_redo;
}

static bool is_markdown(void)
{
    return may_edit() && note.document.format == FORMAT_MARKDOWN;
}

static bool has_open(void)
{
    int open, ticked;

    document_count_items(&note.document, &open, &ticked);
    return may_edit() && open > 0;
}

static bool has_ticked(void)
{
    int open, ticked;

    document_count_items(&note.document, &open, &ticked);
    return may_edit() && ticked > 0;
}

static bool has_items(void)
{
    return has_open() || has_ticked();
}

static bool is_shopper(void)
{
    return may_edit() && note.document.format == FORMAT_SHOPPER;
}

static bool has_title(void)
{
    char title[2];

    return may_edit() && document_title(&note.document, title, 2) >= 0;
}

static bool is_in_folder(void)
{
    return !rb->strncasecmp(note.path, NOTES_FOLDER "/",
                            sizeof(NOTES_FOLDER)) &&
           !rb->strchr(note.path + sizeof(NOTES_FOLDER), '/');
}

static const struct {
    ui_text_id name;
    bool (*is_possible)(void);
    void (*run)(void);
} note_choices[] = {
    { NOTES_UNDO, has_undo, note_undo },
    { NOTES_REDO, has_redo, note_undo },
    { NOTES_UNTICK_ALL, has_ticked, untick_all },
    { NOTES_DELETE_TICKED, has_ticked, delete_ticked },
    { NOTES_TICK_ALL, has_open, tick_all },
    { NOTES_TICKED_ITEMS, has_items, choose_ticked_place },
    { NOTES_CATEGORIES, is_shopper, switch_categories },
    { NOTES_ADD_ITEMS, may_edit, add_item },
    { NOTES_ADD_TEXT, is_markdown, add_text },
    { NOTES_ADD_HEADING, may_edit, add_heading },
    { NOTES_FIND, NULL, find },
    { NOTES_CHANGE_TITLE, has_title, edit_title },
    { NOTES_PIN_OR_UNPIN, is_in_folder, switch_pin },
    { NOTES_DELETE_THE_NOTE, is_in_folder, delete_note },
};

void note_menu(void)
{
    const char *names[ARRAYLEN(note_choices)];
    uint8_t choices[ARRAYLEN(note_choices)];
    int count = 0, chosen;

    for (unsigned i = 0; i < ARRAYLEN(note_choices); i++) {
        if (note_choices[i].is_possible && !note_choices[i].is_possible())
            continue;
        choices[count] = i;
        names[count++] = ui_tr(note_choices[i].name);
    }
    chosen = notes_menu(ui_tr(NOTES_NOTE), names, count, NULL);
    if (chosen >= 0)
        note_choices[choices[chosen]].run();
}
