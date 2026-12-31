/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The texts of lib/ui/ui_texts.h for a test on a PC, always in English */
#include "lib/ui/ui_texts.h"
#include "lib/ui/ui_texts_part.h"
#include "lang.h"
#include "plugintexts/ui_english.h"
#ifdef APP_TEXTS
#include APP_TEXTS_H
#endif

static const char *const rockbox_english[] = {
#include "lang_english.h"
};

const char *ui_tr(int id)
{
    if (id < UI_FIRST_LIBRARY_TEXT)
        return rockbox_english[id];
#ifdef APP_TEXTS
    if (id >= UI_FIRST_APP_TEXT)
        return ui_english_text(&APP_TEXTS, id - UI_FIRST_APP_TEXT);
#endif
    return ui_english_text(&ui_texts, id - UI_FIRST_LIBRARY_TEXT);
}

void ui_tr_all(const char **texts, const ui_text_id *ids, int count)
{
    for (int i = 0; i < count; i++)
        texts[i] = ui_tr(ids[i]);
}

/* The first of a plural's ids is for one, the last for any other number */
const char *ui_plural(int plural, unsigned number)
{
    return ui_tr(number == 1 ? plural : plural + 4);
}

void ui_texts_use_english(bool yes)
{
    (void)yes;
}

void ui_texts_load(const struct ui_text_table *app_texts)
{
    (void)app_texts;
}
