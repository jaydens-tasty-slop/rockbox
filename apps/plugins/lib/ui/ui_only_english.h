/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What an app with TEXTS_STAY_ENGLISH has in place of the library's files for
 * all languages: the linker leaves out a file whose functions the app has
 * itself. Its plugintexts/APP_english.h includes this. */
#ifndef PLUGIN_UI_ONLY_ENGLISH_H
#define PLUGIN_UI_ONLY_ENGLISH_H

#include "ui_internal.h"
#include "ui_linebreak.h"
#include "ui_plural.h"

/* ui_plural.c */
enum plural_form plural_form(enum plural_rule rule, unsigned number)
{
    (void)rule;
    return number == 1 ? FORM_ONE : FORM_OTHER;
}

/* ui_linebreak.c: a name in Chinese may break before a full stop */
int ui_line_break(const char *text, int fits)
{
    int end = fits;

    while (end > 0 && text[end] != ' ')
        end--;
    return end > 0 ? end : fits;
}

/* ui_order_entries.c */
void ui_order_entries(const char **ordered, const char *const *strings,
                      int count)
{
    memcpy(ordered, strings, count * sizeof(ordered[0]));
}

#ifdef UI_LOG_TEXTS                 /* ui_log_text.c */
uint16_t *ui_log_seen;

void ui_log_text(const char *what, const char *text)
{
    (void)what;
    (void)text;
}
#endif

#endif
