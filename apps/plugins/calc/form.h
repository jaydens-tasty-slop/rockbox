/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A page that is filled in: fields on cards, and results below that follow
 * them at once. */
#ifndef CALC_FORM_H
#define CALC_FORM_H

#include "lib/ui/ui.h"

struct form_field {
    /* "R1", with label.h's signs, or NULL: `text` */
    const char *label;
    double *number;             /* NULL: it is a function of x */
    char *function;             /* EDITOR_MAX_TOKENS + 1 */
    ui_text_id text;
};

struct form {
    ui_text_id title;
    const char *formula;        /* what is worked out, or NULL */
    const struct form_field *fields;
    int count, columns;
    void (*draw_results)(struct rect area);
    void (*changed)(void);      /* a field was; may be NULL */
    /* true: the field was dealt with some other way than by typing */
    bool (*choose)(int field);  /* may be NULL */
};

void form_draw(const struct form *form);
bool form_event(const struct form *form, const struct ui_event *event);

/* One result, cut off the top of *area: its name, and a number or label */
void form_result(struct rect *area, const char *name, const char *value);
/* The same with a number to write */
void form_number(struct rect *area, const char *name, double value);
/* In words, where there is no result */
void form_message(struct rect area, const char *text);

#endif
