/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Deleted notes: they can come back until the folder is emptied. */
#include "notes.h"
#include "folder.h"
#include "note_actions.h"
#include "note_list.h"

enum { ID_EMPTY = 1 };

static void enter(void)
{
    note_list_load(DELETED_FOLDER, false, NULL);
}

static void look_at(int index)
{
    char path[MAX_PATH];

    folder_path(index, path);
    if (!notes_open(path)) {
        enter();
        return;
    }
    note.access = NOTE_IS_DELETED;
    note_open_screen();
}

static void put_back(int index)
{
    char path[MAX_PATH];

    folder_path(index, path);
    ui_toast(ui_tr(card_move_to(path, NOTES_FOLDER) ? NOTES_PUT_BACK_DONE
                                                    : NOTES_NOT_MOVED));
}

static void delete_for_good(int index)
{
    char path[MAX_PATH];

    if (!ui_confirm(ui_tr(NOTES_DELETE_FOR_GOOD_ASK)))
        return;
    folder_path(index, path);
    if (rb->remove(path) < 0)
        ui_toast(ui_tr(NOTES_NOT_DELETED));
}

static void empty_folder(void)
{
    char path[MAX_PATH];
    bool all_gone = true;

    if (!folder_count() || !ui_confirm(ui_tr(NOTES_EMPTY_ASK)))
        return;
    for (int i = 0; i < folder_count(); i++) {
        folder_path(i, path);
        all_gone &= rb->remove(path) >= 0;
    }
    ui_toast(ui_tr(all_gone ? NOTES_EMPTIED : NOTES_SOME_NOT_DELETED));
    enter();
}

static void show_options(int index)
{
    static const ui_text_id ids[] = {
        NOTES_LOOK_AT_IT, NOTES_PUT_BACK, NOTES_DELETE_FOR_GOOD
    };
    const char *choices[ARRAYLEN(ids)];
    const struct summary *summary = folder_summary(index);

    ui_tr_all(choices, ids, ARRAYLEN(choices));
    switch (ui_choose(summary ? summary->title : folder_name(index), choices,
                      ARRAYLEN(choices), 1)) {
    case 0:
        look_at(index);
        return;
    case 1:
        put_back(index);
        break;
    case 2:
        delete_for_good(index);
        break;
    default:
        return;
    }
    enter();
}

/* ---- the screen ---- */

static void draw(void)
{
    struct rect area = ui_screen_area();
    bool has_notes = folder_count() > 0;

    ui_header(&area, ui_tr(NOTES_DELETED_NOTES), true);
    ui_key_hint(&area, has_notes ? ui_tr(NOTES_KEY_CHOOSE) : NULL,
                has_notes ? ui_tr(NOTES_KEY_EMPTY) : NULL);
    if (!has_notes) {
        ui_message(area, UI_ICON_TRASH, ui_tr(NOTES_NOTHING_HERE), NULL);
        return;
    }
    if (UI_TOUCH) {
        ui_button(ui_cut_buttons(&area),
                  ui_tr(NOTES_KEY_EMPTY), UI_NEGATIVE, ID_EMPTY);
        rect_cut_bottom(&area, ui_metrics.gap);
    }
    note_list_draw(area);
}

static bool event(const struct ui_event *event)
{
    if (note_list_event(event))
        return true;
    if (ui_is_onward_press(event)) {
        empty_folder();
        return true;
    }
    switch (event->type) {
    case UI_ACTIVATE:
        if (event->target == ID_EMPTY)
            empty_folder();
        else if (note_list_index(event->target) >= 0)
            show_options(note_list_index(event->target));
        return true;
    case UI_KEY_MENU:
        notes_menu(ui_tr(NOTES_DELETED_NOTES), NULL, 0, NULL);
        return true;
    default:
        return false;
    }
}

const struct ui_screen deleted_screen = {
    .name = "deleted", .enter = enter, .draw = draw, .event = event,
    .tick = note_list_tick,
};
