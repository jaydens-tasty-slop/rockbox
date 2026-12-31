/* SPDX-License-Identifier: GPL-2.0-or-later */
/* All notes: the first screen. */
#include "notes.h"
#include "folder.h"
#include "note_actions.h"
#include "note_list.h"
#include "pins.h"
#include "state.h"

enum { ID_NEW = 1 };

/* ---- opening ---- */

static void open_note(int index)
{
    char path[MAX_PATH];

    folder_path(index, path);
    if (notes_open(path))
        note_open_screen();
    else
        ui_current()->enter();          /* the list's memory was used */
}

/* Where the user was when Notes was closed */
static bool open_last_note(void)
{
    static bool is_done;

    if (is_done)
        return false;
    is_done = true;
    if (!state.open_note[0] || !rb->file_exists(state.open_note) ||
        !notes_open(state.open_note))
        return false;
    note_open_screen();
    return true;
}

static void enter(void)
{
    notes_tell_colors();
    /* the note that was open is the one to come back to */
    if (!open_last_note())
        note_list_load(NOTES_FOLDER, !UI_TOUCH, note.path);
}

/* ---- a new note ---- */

static void add_note(void)
{
    static const ui_text_id kind_ids[] = { NOTES_CHECKLIST, NOTES_TEXT };
    const char *kinds[ARRAYLEN(kind_ids)];
    char title[80] = "";
    int kind;

    ui_tr_all(kinds, kind_ids, ARRAYLEN(kinds));
    kind = ui_choose(ui_tr(NOTES_NEW_NOTE), kinds, ARRAYLEN(kinds), -1);
    if (kind < 0)
        return;
    if (!state.knows_adding)
        ui_splash(HZ, ui_tr(NOTES_FIRST_TITLE));
    if (!notes_ask(title, sizeof(title)) || !title[0])
        return;
    if (notes_create(title))
        note_open_new(kind == 0 ? LINE_ITEM : LINE_TEXT);
    else
        enter();
}

/* ---- a note in the list ---- */

static void delete_note(int index)
{
    char path[MAX_PATH];

    if (!ui_confirm(ui_tr(NOTES_DELETE_NOTE_ASK)))
        return;
    folder_path(index, path);
    ui_toast(ui_tr(card_move_to(path, DELETED_FOLDER) ? NOTES_IN_DELETED
                                                      : NOTES_NOT_MOVED));
}

static void show_options(int index)
{
    const char *const choices[] = {
        ui_tr(UI_OPEN),
        ui_tr(folder_is_pinned(index) ? NOTES_UNPIN : NOTES_PIN),
        ui_tr(LANG_DELETE),
    };
    const struct summary *summary = folder_summary(index);

    switch (ui_choose(summary ? summary->title : folder_name(index), choices,
                      ARRAYLEN(choices), -1)) {
    case 0:
        open_note(index);
        return;
    case 1:
        folder_path(index, note.path);  /* keeps the focus */
        if (!pins_set(folder_name(index), !folder_is_pinned(index)))
            ui_toast(NOT_SAVED_TEXT);
        break;
    case 2:
        delete_note(index);
        break;
    default:
        return;
    }
    enter();
}

static void open_menu(void)
{
    static const ui_text_id ids[] = { NOTES_NEW_NOTE, NOTES_DELETED_NOTES };
    const char *entries[ARRAYLEN(ids)];

    ui_tr_all(entries, ids, ARRAYLEN(entries));
    switch (notes_menu(ui_tr(NOTES_NAME), entries, ARRAYLEN(entries), NULL)) {
    case 0:
        add_note();
        break;
    case 1:
        ui_push(&deleted_screen);
        break;
    }
}

/* ---- the screen ---- */

static void draw(void)
{
    struct rect area = ui_screen_area();
    bool on_note = note_list_index(ui_focus()) >= 0;

    ui_header_action(&area, ui_tr(NOTES_NAME), true, UI_ICON_PLUS, ID_NEW);
    ui_key_hint(&area, ui_tr(on_note ? UI_OPEN : NOTES_KEY_NEW),
                on_note ? ui_tr(NOTES_KEY_MORE) : NULL);
    if (folder_count() == 0) {
        struct rect message = area;
        if (!UI_TOUCH)
            rect_cut_top(&message, 2 * ui_metrics.row);
        ui_message(message, UI_ICON_EDIT, ui_tr(NOTES_NONE_YET),
                   ui_tr(NOTES_HOW_TO_ADD));
    }
    note_list_draw(area);
}

static void activate(int target)
{
    int index = note_list_index(target);

    if (target == ID_NEW || index == NOTE_LIST_NEW)
        add_note();
    else if (index >= 0)
        open_note(index);
}

static bool event(const struct ui_event *event)
{
    int index = note_list_index(event->type == UI_ACTIVATE_LONG
                                ? event->target : ui_focus());

    if (note_list_event(event))
        return true;
    if (ui_is_onward_press(event) && index >= 0) {
        show_options(index);
        return true;
    }
    switch (event->type) {
    case UI_ACTIVATE:
        activate(event->target);
        return true;
    case UI_ACTIVATE_LONG:
        if (!UI_TOUCH || index < 0)
            return false;
        show_options(index);
        return true;
    case UI_KEY_MENU:
        open_menu();
        return true;
    default:
        return false;
    }
}

const struct ui_screen list_screen = {
    .name = "list", .enter = enter, .draw = draw, .event = event,
    .tick = note_list_tick,
};
