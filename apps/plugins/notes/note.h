/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The note that is open: its text, and the file it belongs to. */
#ifndef NOTES_NOTE_H
#define NOTES_NOTE_H

#include "card.h"
#include "document.h"

#define NOTES_FOLDER   "/Notes"
#define DELETED_FOLDER NOTES_FOLDER "/Deleted"

/* May it be changed, and if not, why? */
enum note_access {
    NOTE_CAN_CHANGE,
    NOTE_OLD_ENCODING,          /* not before the user knows that it will
                                 * be UTF-8: note_accept_encoding() */
    NOTE_TOO_BIG, NOTE_NOT_TEXT, NOTE_LONG_NAME, NOTE_CARD_FAULT,
    NOTE_IS_DELETED,
};

struct note {
    char path[MAX_PATH];
    struct document document;
    enum note_access access;
    /* A file that is too big is shown a part at a time */
    int part, parts;

    char *memory;
    int capacity;
    bool is_on_card;
    bool has_card_fault;        /* read only, then */
    struct ui_file_print saved;   /* what its file holds */
    struct ui_file_print half_saved;    /* or this, if a save failed halfway */
    unsigned saved_version;     /* of the document */
};

/* The memory for the text, before anything else */
void note_use_memory(struct note *note, char *memory, int capacity);

/* false: the file can't be read */
bool note_open(struct note *note, const char *path);
bool note_show_part(struct note *note, int part);
/* A new note in the folder, with a title. It is saved at once; false: that
 * failed. */
bool note_create(struct note *note, const char *title);
void note_accept_encoding(struct note *note);

enum note_saving {
    NOTE_SAVED, NOTE_NOT_SAVED,
    NOTE_SAVED_APART,           /* its file was changed by something else
                                 * meanwhile, and stays: the note goes on in
                                 * a new file */
};
bool note_has_changed(const struct note *note);
enum note_saving note_save(struct note *note);

/* The title to show: the first line, or the name of the file */
void note_title(const struct note *note, char *title, int size);

#endif
