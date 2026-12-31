/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Copyright (C) 2002 by Björn Stenberg
 * Copyright (C) 2026 Jayden Milne
 *
 * Partly from keyboard.c. */
/* The on-screen keyboards' shared parts: keyboard.c (the classic one, the
 * text and its edit line) and keyboard_modern.c */
#ifndef _KEYBOARD_INTERNAL_H
#define _KEYBOARD_INTERNAL_H

#include "config.h"
#include "screen_access.h"

#define KBD_BUF_SIZE 500

/* Sentinel picker cell, drawn as an icon (the UI font has no glyph for it):
 * KBD_SPACE inserts a space. */
#define KBD_SPACE 0x2423

#define CHANGED_PICKER 1
#define CHANGED_CURSOR 2
#define CHANGED_TEXT   3

enum ekbd_viewports
{
    eKBD_VP_TEXT = 0,
    eKBD_VP_PICKER,
    eKBD_VP_MENU,
    eKBD_COUNT_VP_COUNT
};

struct keyboard_parameters
{
    struct viewport *kbd_viewports;
    ucschar_t kbd_buf[KBD_BUF_SIZE];
    ucschar_t *kbd_buf_ptr;
    unsigned short max_line_len;
    int default_lines;
    unsigned int last_k;
    unsigned int last_i;
    unsigned short font_w;
    unsigned short font_h;
    unsigned int text_w;
    int curfont;
    int main_y;
#ifdef HAVE_MORSE_INPUT
    int old_main_y;
#endif
    int max_chars;
    int max_chars_text;
    int lines;
    int pages;
    int keyboard_margin;
    int curpos;
#ifdef HAVE_MODERN_KEYBOARD
    /* the edit line as drawn, whichever keyboard is under it */
    int text_x;         /* where its text starts */
    int text_end;       /* the first character past it */
#endif
    int leftpos;
    int page;
    int x;
    int y;
    bool line_edit;
#ifdef HAVE_MODERN_KEYBOARD
    bool modern;        /* the edit line is the modern keyboard's */
#endif
#ifdef HAVE_TOUCHSCREEN
    bool show_buttons;
#endif
};

struct edit_state
{
    char* text;
    int buflen;
    int len_utf8;
    int editpos;        /* Edit position on all screens */
    bool cur_blink;     /* Cursor on/off flag */
    bool hangul;
    ucschar_t hlead, hvowel, htail;
#ifdef HAVE_MORSE_INPUT
    bool morse_mode;
    bool morse_reading;
    unsigned char morse_code;
    int morse_tick;
#endif
    int changed;
};

#ifdef HAVE_MODERN_KEYBOARD
#define KBD_SHARED
void kbd_draw_edit_line(struct keyboard_parameters *pm,
                        struct screen *sc, struct edit_state *state);
/* the caret position nearest X (in the edit line's viewport) */
int kbd_caret_at(struct keyboard_parameters *pm, struct screen *sc,
                 struct edit_state *state, int x);
void kbd_insert_char(struct edit_state *state, ucschar_t ch);
void kbd_backspace(struct edit_state *state);
void kbd_move_cursor(struct edit_state *state, int dir);

/* keyboard_modern.c: edits STATE's text; CUSTOM: a .kbd file's layout, or
 * NULL. 0 accepted, -1 cancelled. */
int kbd_modern_input(struct keyboard_parameters *pm, struct edit_state *state,
                     const ucschar_t *custom);
#else
#define KBD_SHARED static
#endif

#endif /* _KEYBOARD_INTERNAL_H */
