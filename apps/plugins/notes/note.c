/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "note.h"
#include "encoding.h"
#include "lib/ui/ui_path.h"
#include "lib/ui/ui_utf8.h"

/* A note that is almost as large as the memory couldn't grow */
#define ROOM_TO_WRITE 512
#define FILE_NAME 48

void note_use_memory(struct note *note, char *memory, int capacity)
{
    memset(note, 0, sizeof(*note));
    note->memory = memory;
    note->capacity = MIN(capacity, MOST_TEXT);
}

/* ---- reading ---- */

/* A part and what is searched after it are a quarter of the memory: an old
 * encoding needs the rest to become UTF-8 */
static int part_size(const struct note *note)
{
    return note->capacity / 5;
}

/* A part begins with a line, if one begins within this many bytes */
static int most_searched(const struct note *note)
{
    return note->capacity / 20;
}

/* Where part `part` begins: the memory is used to look */
static int part_start(const struct note *note, int file, int part)
{
    int place = part * part_size(note), size = rb->ffilesize(file), length;

    if (part == 0 || place >= size)
        return MIN(place, size);
    if (rb->lseek(file, place, SEEK_SET) != place)
        return place;
    length = rb->read(file, note->memory, most_searched(note));
    for (int i = 0; i < length; i++)
        if (note->memory[i] == '\n')
            return place + i + 1;
    for (int i = 0; i < length; i++)
        if (!ui_utf8_is_inside(note->memory + i))
            return place + i;
    return place;
}

/* Fill the memory from the file; returns the size, or -1 */
static int read_text(struct note *note, int file, bool in_parts)
{
    int start = 0, end = rb->ffilesize(file);

    if (in_parts) {
        note->parts = MAX((end + part_size(note) - 1) / part_size(note), 1);
        start = part_start(note, file, note->part);
        end = part_start(note, file, note->part + 1);
    }
    if (end < start || end - start > note->capacity ||
        rb->lseek(file, start, SEEK_SET) != start ||
        rb->read(file, note->memory, end - start) != end - start)
        return -1;
    return end - start;
}

/* The text as UTF-8. Returns its size, or -1: not enough memory, or a code
 * page that can't be used. */
static int read_as_utf8(struct note *note, int file, bool in_parts,
                        int codepage)
{
    int size = read_text(note, file, in_parts);

    if (size < 0)
        return -1;
    size = encoding_to_utf8(note->memory, note->capacity, size, codepage);
    if (size >= 0 && encoding_of(note->memory, size) != ENCODING_UTF8)
        return -1;
    return size;
}

static int read_old_encoding(struct note *note, int file, bool in_parts)
{
    enum { PLAYERS_CODEPAGE = -1, LATIN_1 = 0 };
    int size = read_as_utf8(note, file, in_parts, PLAYERS_CODEPAGE);

    return size >= 0 ? size : read_as_utf8(note, file, in_parts, LATIN_1);
}

static bool read_note(struct note *note, int file, bool in_parts)
{
    int size = read_text(note, file, in_parts);
    enum encoding encoding;

    if (size < 0)
        return false;
    note->saved = UI_FILE_EMPTY;
    ui_file_add(&note->saved, note->memory, size);
    note->half_saved = note->saved;
    encoding = encoding_of(note->memory, size);
    if (in_parts)
        note->access = NOTE_TOO_BIG;
    if (encoding == ENCODING_NOT_TEXT)
        note->access = NOTE_NOT_TEXT;
    if (encoding == ENCODING_OLD) {
        size = read_old_encoding(note, file, in_parts);
        if (!in_parts)
            note->access = NOTE_OLD_ENCODING;
    }
    if (size < 0)
        return false;
    document_open(&note->document, note->memory, note->capacity, size,
                  format_of_path(note->path));
    return true;
}

static bool open_part(struct note *note, int part)
{
    int file = rb->open(note->path, O_RDONLY);
    bool is_whole, is_read;

    if (file < 0)
        return false;
    note->part = part;
    note->parts = 1;
    note->access = NOTE_CAN_CHANGE;
    is_whole = rb->ffilesize(file) + ROOM_TO_WRITE <= note->capacity;
    is_read = (is_whole && read_note(note, file, false)) ||
              read_note(note, file, true);
    rb->close(file);
    if (is_read && note->access == NOTE_CAN_CHANGE &&
        !card_can_write(note->path))
        note->access = NOTE_LONG_NAME;
    if (is_read && note->has_card_fault)
        note->access = NOTE_CARD_FAULT;
    note->saved_version = note->document.version;
    return is_read;
}

bool note_open(struct note *note, const char *path)
{
    enum ui_file_recovery recovery;

    rb->strlcpy(note->path, path, sizeof(note->path));
    note->is_on_card = true;
    recovery = ui_file_try_recover(note->path);
    note->has_card_fault = recovery == UI_FILE_UNSURE;
    /* never the half of a note that could then be saved as all of it */
    return recovery != UI_FILE_INCOMPLETE && open_part(note, 0);
}

bool note_show_part(struct note *note, int part)
{
    return open_part(note, part);
}

void note_accept_encoding(struct note *note)
{
    if (note->access == NOTE_OLD_ENCODING)
        note->access = NOTE_CAN_CHANGE;
}

/* ---- saving ---- */

bool note_has_changed(const struct note *note)
{
    return note->document.version != note->saved_version;
}

/* Has anything else written to the note's file since it was read? */
static enum ui_file_state look_at_file(const struct note *note, bool *is_ours)
{
    struct ui_file_print now;
    enum ui_file_state state = ui_file_check(note->path, &now);

    *is_ours = state == UI_FILE_READ && note->is_on_card &&
               (ui_file_is_same(now, note->saved) ||
                ui_file_is_same(now, note->half_saved));
    return state;
}

static enum ui_file_result write_note(struct note *note)
{
    const struct document *document = &note->document;
    enum ui_file_result result = ui_file_save(note->path, document->text,
                                              document->size);

    if (result == UI_FILE_NOT_SAVED)
        return result;
    note->is_on_card = true;
    note->half_saved = UI_FILE_EMPTY;
    ui_file_add(&note->half_saved, document->text, document->size);
    if (result == UI_FILE_SAVED) {
        note->saved = note->half_saved;
        note->saved_version = document->version;
    }
    return result;
}

/* In a new file beside its own */
static bool save_apart(struct note *note)
{
    char before[MAX_PATH];
    char *slash;
    enum ui_file_result result = UI_FILE_NOT_SAVED;

    rb->strlcpy(before, note->path, sizeof(before));
    slash = rb->strrchr(before, '/');
    if (!slash)
        return false;
    *slash = '\0';
    if (card_free_path(note->path, before, slash + 1))
        result = write_note(note);
    *slash = '/';
    if (result == UI_FILE_NOT_SAVED)
        rb->strlcpy(note->path, before, sizeof(note->path));
    return result == UI_FILE_SAVED;
}

enum note_saving note_save(struct note *note)
{
    enum ui_file_state state;
    bool is_ours;

    if (!note_has_changed(note))
        return NOTE_SAVED;
    /* the last save may have failed halfway */
    if (!ui_file_recover(note->path))
        return NOTE_NOT_SAVED;
    state = look_at_file(note, &is_ours);
    if (state == UI_FILE_FAILS)
        return NOTE_NOT_SAVED;
    if (state == UI_FILE_MISSING || is_ours)
        return write_note(note) == UI_FILE_SAVED ? NOTE_SAVED
                                                 : NOTE_NOT_SAVED;
    return save_apart(note) ? NOTE_SAVED_APART : NOTE_NOT_SAVED;
}

bool note_create(struct note *note, const char *title)
{
    char name[FILE_NAME], file_name[FILE_NAME + 8];
    struct document *document = &note->document;

    if (!rb->dir_exists(NOTES_FOLDER))
        rb->mkdir(NOTES_FOLDER);
    card_name_from_title(name, sizeof(name), title);
    rb->snprintf(file_name, sizeof(file_name), "%s.txt",
                 name[0] ? name : "Note");
    if (!card_free_path(note->path, NOTES_FOLDER, file_name))
        return false;
    note->part = 0;
    note->parts = 1;
    note->access = NOTE_CAN_CHANGE;
    note->is_on_card = false;
    note->has_card_fault = false;
    document_open(document, note->memory, note->capacity, 0,
                  FORMAT_MARKDOWN);
    note->saved_version = document->version;
    if (document_insert(document, 0, LINE_HEADING, -1, title) < 0)
        return false;
    document->can_undo = false;         /* it wouldn't be a note then */
    return write_note(note) == UI_FILE_SAVED;
}

/* ---- titles ---- */

void note_title(const struct note *note, char *title, int size)
{
    if (note->part > 0 || document_title(&note->document, title, size) < 0 ||
        !title[0])
        path_title(title, size, note->path);
}
