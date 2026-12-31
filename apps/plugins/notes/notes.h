/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the screens of Notes share, and how they open each other. */
#ifndef NOTES_H
#define NOTES_H

#include "lib/ui/ui.h"
#include "lang.h"
#include "plugintexts/notes.h"
#include "note.h"
#include "rows.h"

/* The note on the note's screen. The list of notes and the open note use the
 * same memory, one at a time. */
extern struct note note;

/* The memory for the names of a folder's notes */
char *notes_memory(size_t *size);

/* ---- the open note ---- */

/* false: it can't be read, and that was said */
bool notes_open(const char *path);
bool notes_create(const char *title);
bool notes_show_part(int part);

#define NOT_SAVED_TEXT ui_tr(UI_SMALL ? NOTES_NOT_SAVED_SHORT \
                                      : NOTES_NOT_SAVED)

/* It has changed: it will be saved soon, whatever is done meanwhile */
void notes_changed(void);
/* Save now, before anything that takes the screen or the card. false: that
 * failed, and it was said. */
bool notes_save(void);
bool notes_is_unsaved(void);    /* the last try failed */
/* Asks or says why not */
bool notes_may_change(void);

/* For this note: a .shopper has its own */
enum ticked_place notes_ticked_place(void);
void notes_set_ticked_place(enum ticked_place place);

/* The keyboard, with `words` in it. false: the user went back. */
bool notes_ask(char *words, int size);

/* ---- screens ---- */

extern const struct ui_screen list_screen, deleted_screen, note_screen;
void note_open_screen(void);
/* Saves. false: that failed, and the user wants to stay. */
bool note_may_leave(void);
/* A note made just now: go on writing it */
void note_open_new(enum line_kind kind);
bool note_title_fits(void);
/* The note's screen comes first, with this file */
void note_open_first(const char *path);

/* Its tints of the theme's colours, for ui_use_colors(): in enter() */
ui_color notes_pill_color(void);
ui_color notes_handle_color(void);
void notes_tell_colors(void);

/* The app's menu with these entries first */
int notes_menu(const char *title, const char *const *entries, int count,
               int *selected);

#endif
