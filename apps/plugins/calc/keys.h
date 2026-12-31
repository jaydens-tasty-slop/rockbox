/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The calculator's two keypads: which keys they have, and what is on them. */
#ifndef CALC_KEYS_H
#define CALC_KEYS_H

#include "keypad.h"

/* What is being typed */
enum keys_use {
    KEYS_CALCULATOR,            /* the tab says which keypad; = works it out */
    KEYS_NUMBER,                /* for a form: the basic one, and OK */
    KEYS_FUNCTION,              /* of x, which has a key of its own */
};

/* The function keys do something else after 2nd or Var, for one press */
enum keys_layer { LAYER_MAIN, LAYER_SECOND, LAYER_VARIABLES };

void keys_begin(enum keys_use use);
bool keys_are_scientific(void);
const struct keypad *keys_keypad(void);
/* What the key with this code does now: a token or an enum key_code */
int keys_code(int code);
/* true: it was 2nd or Var */
bool keys_change_layer(int code);
/* With CALC_PAGES: between the digits and the functions, where one press leads
 * back */
void keys_turn_page(void);
/* A key was used. true: the keys look different now */
bool keys_leave_layer(int code);

#endif
