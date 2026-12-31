/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Notes: short notes and checklists, as text files. This file has what goes
 * on whatever is on the screen: the memory, saving and leaving. */
#include "pins.h"
#include "notes.h"
#include "page.h"
#include "state.h"
#include "plugintexts/notes_english.h"

/* A change is on the card this long after the last one, at the latest when
 * something else takes the screen */
#define SAVE_AFTER   (2 * HZ)
#define SAVE_POLL_HZ 2

struct note note;

static char *memory;
static size_t memory_size;

/* ---- the memory ---- */

char *notes_memory(size_t *size)
{
    *size = memory_size;
    return memory;
}

/* A sixth is for the rows: enough for lines of 20 letters */
static void divide_memory(void)
{
    int rows_size = memory_size / 6 & ~3;
    int text_size = memory_size - rows_size;

    note_use_memory(&note, memory + rows_size, text_size);
}

static bool will_save, has_failed;
static long save_at;

static void show_opened(void)
{
    will_save = has_failed = false;
    page_open((struct row *)memory, memory_size / 6 / sizeof(struct row));
    page_focus_first();
}

/* ---- opening ---- */

bool notes_open(const char *path)
{
    divide_memory();
    if (!note_open(&note, path)) {
        ui_toast(ui_tr(UI_SMALL ? NOTES_CARD_UNREADABLE_SHORT
                                : NOTES_CARD_UNREADABLE));
        return false;
    }
    show_opened();
    return true;
}

bool notes_create(const char *title)
{
    divide_memory();
    if (!note_create(&note, title)) {
        ui_toast(NOT_SAVED_TEXT);
        return false;
    }
    show_opened();
    return true;
}

bool notes_show_part(int part)
{
    if (!note_show_part(&note, part)) {
        ui_toast(ui_tr(NOTES_UNREADABLE));
        return false;
    }
    show_opened();
    return true;
}

/* ---- saving ---- */

void notes_changed(void)
{
    will_save = true;
    save_at = *rb->current_tick + SAVE_AFTER;
    ui_set_poll_rate(SAVE_POLL_HZ);
}

bool notes_is_unsaved(void)
{
    return has_failed;
}

static enum note_saving try_to_save(void)
{
    enum note_saving saving = note_save(&note);

    will_save = false;
    has_failed = saving == NOTE_NOT_SAVED;
    ui_set_poll_rate(0);
    ui_log("save %d", saving);
    return saving;
}

bool notes_save(void)
{
    bool had_failed = has_failed;

    switch (try_to_save()) {
    case NOTE_SAVED_APART:
        ui_toast(ui_tr(UI_SMALL ? NOTES_SAVED_APART_SHORT
                                : NOTES_SAVED_APART));
        return true;
    case NOTE_NOT_SAVED:
        if (!had_failed)
            ui_redraw();                /* the note's screen says it */
        return false;
    default:
        if (had_failed)
            ui_redraw();
        return true;
    }
}

static void poll(void)
{
    if (will_save && TIME_AFTER(*rb->current_tick, save_at))
        notes_save();
}

/* ---- asking ---- */

bool notes_may_change(void)
{
    static const ui_text_id reasons[] = {
        [NOTE_TOO_BIG] = NOTES_TOO_BIG_HERE,
        [NOTE_NOT_TEXT] = NOTES_NOT_PLAIN_TEXT,
        [NOTE_LONG_NAME] = NOTES_NAME_TOO_LONG,
        [NOTE_CARD_FAULT] = NOTES_CARD_FAULT,
        [NOTE_IS_DELETED] = NOTES_PUT_BACK_FIRST,
    };

    if (note.access == NOTE_CAN_CHANGE)
        return true;
    if (note.access != NOTE_OLD_ENCODING) {
        ui_toast(ui_tr(reasons[note.access]));
        return false;
    }
    if (!ui_confirm(ui_tr(NOTES_SAVE_AS_UTF8)))
        return false;
    note_accept_encoding(&note);
    return true;
}

bool notes_ask(char *words, int size)
{
    /* the keyboard lets USB have the card without asking */
    if (ui_current() == &note_screen)
        notes_save();
    return ui_edit_text(words, size);
}

enum ticked_place notes_ticked_place(void)
{
    if (note.document.format != FORMAT_SHOPPER)
        return state.ticked;
    if (document_view(&note.document).only_wanted)
        return TICKED_HIDE;
    return state.ticked == TICKED_HIDE ? TICKED_SINK
                                       : (enum ticked_place)state.ticked;
}

void notes_set_ticked_place(enum ticked_place place)
{
    struct shopper_view view = document_view(&note.document);

    if (note.document.format != FORMAT_SHOPPER || place != TICKED_HIDE)
        state.ticked = place;
    if (note.document.format == FORMAT_SHOPPER &&
        view.only_wanted != (place == TICKED_HIDE) && notes_may_change()) {
        view.only_wanted = place == TICKED_HIDE;
        document_set_view(&note.document, view);
        notes_changed();
    }
}

/* ---- the menu ---- */

ui_color notes_pill_color(void)
{
    return ui_mix(ui_colors.background, ui_colors.accent, 25);
}

ui_color notes_handle_color(void)
{
    return ui_mix(ui_colors.background, ui_colors.text_dim, 70);
}

void notes_tell_colors(void)
{
    const ui_color colors[] = { notes_pill_color(), notes_handle_color() };

    ui_use_colors(colors, ARRAYLEN(colors));
}

int notes_menu(const char *title, const char *const *entries, int count,
               int *selected)
{
    const struct ui_app_menu menu = {
        .title = title, .entries = entries, .count = count,
        .selected = selected,
        .help = ui_tr(NOTES_HELP),
    };

    if (ui_current() == &note_screen)
        notes_save();                   /* a menu may lead to USB */
    int chosen = ui_app_menu(&menu);
    notes_tell_colors();                /* the look may be another now */
    return chosen;
}

/* ---- */

/* From the file browser: the note alone, and then back to there */
static bool is_viewer;

static bool is_in_note(void)
{
    return ui_current() == &note_screen && note.memory;
}

static bool may_leave(void)
{
    return !is_in_note() || note_may_leave();
}

static void leave(enum plugin_status status)
{
    bool in_note = is_in_note();

    (void)status;
    if (in_note)
        try_to_save();
    rb->strlcpy(state.open_note, in_note && !is_viewer ? note.path : "",
                sizeof(state.open_note));
    state_save();
}

enum plugin_status plugin_start(const void *parameter)
{
    struct ui_app app = {
        .name = "notes", .first = &list_screen, .poll = poll, .leave = leave,
        .may_leave = may_leave, .uses_plugin_buffer = true,
        .texts = &notes_texts,
    };

    /* the texts have their part of the plugin buffer */
    ui_texts_load(app.texts);
    memory = ui_plugin_memory(&memory_size);
    ALIGN_BUFFER(memory, memory_size, sizeof(int));
    state_load();
    pins_recover();
    ui_log("%d bytes for notes", (int)memory_size);
    if (parameter) {
        is_viewer = true;
        note_open_first(parameter);
        app.first = &note_screen;
    }
    return ui_run(&app);
}
