/* SPDX-License-Identifier: GPL-2.0-or-later */
/* In the place of lib/ui's texts on a player without that library, which has
 * no translations: RockTrack is in English there. */
#include "rt.h"
#include "lib/ui/ui_internal.h"
#include "lib/ui/ui_texts_part.h"
#include "plugintexts/ui_english.h"

static const struct ui_text_table *texts;

bool ui_mirrored;
const char *(*ui_order_line)(const char *line);

void ui_texts_stay_english(const struct ui_text_table *app_texts)
{
    texts = app_texts;
}

void *ui_plugin_memory(size_t *size)
{
    return rb->plugin_get_buffer(size);
}

const char *ui_tr(int id)
{
    if (id < UI_FIRST_LIBRARY_TEXT)
        return (const char *)rb->str(id);
    if (id < UI_FIRST_APP_TEXT)
        return ui_english_text(&ui_texts, id - UI_FIRST_LIBRARY_TEXT);
    return ui_english_text(texts, id - UI_FIRST_APP_TEXT);
}

void ui_tr_all(const char **out, const ui_text_id *ids, int count)
{
    for (int i = 0; i < count; i++)
        out[i] = ui_tr(ids[i]);
}

const char *ui_plural(int plural, unsigned number)
{
    return ui_tr(plural + (number == 1 ? 0 : 4));   /* _ONE and _OTHER */
}
