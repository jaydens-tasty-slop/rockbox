/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The texts on the screen in the log, for tests of another language. In a file
 * of its own: an app that is only in English does without it. */
#include "ui_internal.h"
#include "ui_texts_try.h"

#ifdef UI_LOG_TEXTS
uint16_t *ui_log_seen;

/* Is it the first time? Now and then an old one is new again: two texts can
 * have the same place. */
static bool is_new(unsigned hash)
{
    uint16_t *place =
        &ui_log_seen[hash % (UI_LOG_MEMORY / sizeof(*ui_log_seen))];
    bool is_new = *place != hash >> 16;

    *place = hash >> 16;
    return is_new;
}

#ifdef SIMULATOR
/* A place for a number or a word that nothing was put in: %d, %s, {1} */
static bool has_empty_place(const char *text)
{
    for (; *text; text++) {
        if (text[0] == '%' && text[1] && rb->strchr("dus", text[1]))
            return true;
        if (text[0] == '{' && isdigit(text[1]) && text[2] == '}')
            return true;
    }
    return false;
}
#endif

void ui_log_text(const char *what, const char *text)
{
#ifdef SIMULATOR
    if (has_empty_place(text))
        ui_log("empty place %s: %s", ui_trying() ? ui_trying() : "", text);
    if (ui_trying()) {
        if (!rb->strcmp(what, "cut"))
            ui_log("try %s cut %s", ui_trying(), text);
        return;
    }
#endif
    if (ui_log_seen && is_new(ui_text_hash(text) ^ what[0]))
        ui_log("%s %s", what, text);
}
#endif
