/* SPDX-License-Identifier: GPL-2.0-or-later */
/* An account's code on the screen, and the time it has left. */
#ifndef AUTHENTICATOR_CODE_VIEW_H
#define AUTHENTICATOR_CODE_VIEW_H

#include "moment.h"
#include "lib/ui/ui.h"

#define CODE_TEXT 12            /* "1234 56789" */

/* The next code shows, and the present one is in its last seconds */
#define NEXT_CODE_MS 10000
#define LAST_SECONDS_MS 5000

/* Read once, then drawn */
struct shown_code {
    char code[CODE_TEXT];       /* dashes: there is none */
    char before[CODE_TEXT];     /* the code that rolls away, or "" */
    char next[CODE_TEXT];       /* "" until it is nearly time */
    bool has_time_left;         /* false: counted, or there is no code */
    int permille_left, seconds_left;
    int urgency;                /* percent, up to 100 in the last seconds */
};

void code_read(struct shown_code *shown, int account,
               const struct moment *now);
/* Between these moments more than the time left has changed. If there is a
 * new code this starts it rolling in: draw it all again. */
bool code_has_changed(int account, const struct moment *before,
                      const struct moment *now);

/* false: dashes stand for it */
bool code_is_shown(const struct shown_code *shown);

/* The code of a counted account shows until another is made */
enum accounts_result code_use_counter(int account);
/* The accounts have moved */
void code_forget_counted(void);

/* `behind` is the colour it stands on */
void code_draw(struct rect r, const struct shown_code *shown,
               ui_color behind, enum ui_align align);
/* The ring that empties; the last seconds are counted down in it */
void code_draw_ring(struct rect r, const struct shown_code *shown);
void code_draw_bar(struct rect r, const struct shown_code *shown);

#endif
