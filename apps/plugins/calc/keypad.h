/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A keypad: a table of keys, drawn as a grid. What a key is for shows in its
 * surface and colour. */
#ifndef CALC_KEYPAD_H
#define CALC_KEYPAD_H

#include "lib/ui/ui.h"

enum key_role {
    ROLE_DIGIT,
    ROLE_FUNCTION,
    ROLE_OPERATOR,
    ROLE_CLEAR,
    ROLE_EQUALS,                /* the main action */
    ROLE_MEMORY,                /* no surface: rarely used */
};

struct key {
    unsigned char code;
    unsigned char role;
};

struct keypad {
    const struct key *keys;     /* row by row */
    int columns, rows;
    bool low_first_row;         /* it is two thirds as high as the others */
    /* The key's label (label.h). The pad's owner knows what the codes are. */
    const char *(*label)(int code);
    /* NULL, or: the key is switched on, or has something to give */
    bool (*is_on)(int code);
    /* NULL, or: the key does nothing now, and is dim */
    bool (*is_off)(int code);
    int first_id;               /* key i is target first_id + i */
};

/* When a screen with a keypad comes up: its tints, for ui_use_colors() */
void keypad_use_colors(void);
void keypad_draw(struct rect r, const struct keypad *keypad);
/* The code of the key with this target, or 0 */
int keypad_code(const struct keypad *keypad, int target);
/* When ui_speaks(): this key was pressed, and it did something */
void keypad_say(const struct keypad *keypad, int code);
/* The target of the key with this code, or 0 */
int keypad_target(const struct keypad *keypad, int code);

#endif
