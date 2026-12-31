/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What can be done with the open note and with one of its rows. */
#ifndef NOTES_NOTE_ACTIONS_H
#define NOTES_NOTE_ACTIONS_H

#include "notes.h"

/* A tap or Select on a row */
void row_activate(int row);
/* All else that can be done with it, to choose from */
void row_options(int row);

/* New lines, one after another, until none is written */
void note_add_lines(enum line_kind kind);
/* What the button adds: items to a list, texts to a text */
enum line_kind note_kind_to_add(void);
void note_set_kind_to_add(enum line_kind kind);

void note_undo(void);
void note_menu(void);

#endif
