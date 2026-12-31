/* SPDX-License-Identifier: GPL-2.0-or-later */
/* An expression while it is typed. Keys that make no sense where the cursor
 * is do nothing, or what was surely meant: a second operator replaces the
 * first, and a point alone becomes "0.". */
#ifndef CALC_EDITOR_H
#define CALC_EDITOR_H

#include <stdbool.h>

#define EDITOR_MAX_TOKENS 80

struct editor {
    char tokens[EDITOR_MAX_TOKENS + 1];
    int length;
    int cursor;                 /* between tokens: 0..length */
};

void editor_clear(struct editor *editor);
/* Replace everything; false: cut to what fits. The cursor is at the end. */
bool editor_set(struct editor *editor, const char *tokens);
/* The same with a number, as if typed. It is put in brackets if it is
 * negative and `next` would bind tighter than its minus. */
void editor_set_number(struct editor *editor, double number, char next);

/* false: nothing changed */
bool editor_type(struct editor *editor, char token);
bool editor_backspace(struct editor *editor);
bool editor_move(struct editor *editor, int steps);
/* Of the number before the cursor */
bool editor_change_sign(struct editor *editor);

/* The number before the cursor, or ending there: where it starts */
int editor_number_start(const struct editor *editor);

#endif
