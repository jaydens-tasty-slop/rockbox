/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What blackjack.c uses of the plugin UI library */
#ifndef TEST_UI_H
#define TEST_UI_H

#include "plugin.h"

struct ui_screen { const char *name; };
struct ui_texts { int unused; };
struct ui_app {
    const char *name;
    const struct ui_screen *first;
    void (*leave)(enum plugin_status status);
    bool left_is_used;
    const struct ui_texts *texts;
};
enum plugin_status ui_run(const struct ui_app *app);

#define ui_tr(id) #id
static inline void ui_texts_load(const struct ui_texts *texts)
{
    (void)texts;
}

#endif
