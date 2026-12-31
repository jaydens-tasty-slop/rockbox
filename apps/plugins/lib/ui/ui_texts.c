/* SPDX-License-Identifier: GPL-2.0-or-later */
/* An app's texts and the library's own in the player's language: read once,
 * when the app opens, into the end of the plugin buffer. In English nothing is
 * read, and the texts are those in the plugin. */
#include "ui_internal.h"
#include "ui_order.h"
#include "ui_plural.h"
#include "ui_texts_file.h"
#include "ui_texts_try.h"
#include "lang.h"
#include "plugintexts/ui_english.h"

#ifdef UI_WHOLE_ENGLISH
static bool falls_back;         /* in English on a player that isn't */
#endif

static struct text_set {
    const struct ui_text_table *english;
    const struct ui_texts_part *part;       /* NULL: English */
} library, app;

/* The plugin buffer, less what texts took from its end */
static struct ui_texts_memory memory;

/* ---- loading ---- */

/* The language set may not be the one shown: its file or its flash slot can be
 * missing, damaged or another build's. Every translation has a word for Yes. */
static bool rockbox_is_in_english(void)
{
    return !rb->strcmp((const char *)rb->str(LANG_SET_BOOL_YES), "Yes");
}

static int open_language(void)
{
    const char *language = (const char *)rb->global_settings->lang_file;
    char path[MAX_PATH];

    if (!language[0] || rockbox_is_in_english())
        return -1;
    rb->snprintf(path, sizeof(path), LANG_DIR "/%s.apps", language);
    return rb->open(path, O_RDONLY);
}

static void take_plugin_buffer(void)
{
    size_t size;
    char *buffer = rb->plugin_get_buffer(&size);

    memory.start = (char *)ALIGN_UP((uintptr_t)buffer, sizeof(uint32_t));
    memory.size = size - MIN(size, (size_t)(memory.start - buffer));
}

#ifdef UI_LOG_TEXTS
/* Not static: a large app on a small player has no 512 bytes to spare */
static void take_memory_for_log(void)
{
    if (!ui_texts_are_translated() || memory.size < UI_LOG_MEMORY)
        return;
    memory.size -= UI_LOG_MEMORY;
    ui_log_seen = (uint16_t *)(memory.start +
                               ALIGN_DOWN(memory.size, sizeof(uint32_t)));
    rb->memset(ui_log_seen, 0, UI_LOG_MEMORY);
}
#else
static void take_memory_for_log(void) {}
#endif

/* As the app's own texts are: without them it is in English */
static void set_direction(void)
{
    ui_mirrored = app.part && app.part->from_right;
    ui_order_line = ui_mirrored ? ui_order_from_right : NULL;
}

/* Both or none: half of the texts in English would be a mix */
static void read_both(int file, struct ui_texts_memory *room)
{
    struct ui_texts_memory before = *room;

    app.part = ui_texts_read(file, app.english, room);
    if (app.part && app.part->from_right && !ui_has_right_to_left)
        app.part = NULL;
    library.part =
        app.part ? ui_texts_read(file, library.english, room) : NULL;
    if (library.part)
        return;
    app.part = NULL;
    *room = before;
}

static void note_fall_back(void)
{
#ifdef UI_WHOLE_ENGLISH
    falls_back = !app.part && !rockbox_is_in_english();
#endif
}

void ui_texts_load(const struct ui_text_table *app_texts)
{
    if (app.english == app_texts)
        return;
    app.english = app_texts;
    library.english = &ui_texts;
    take_plugin_buffer();

    int file = open_language();
    if (file >= 0) {
        read_both(file, &memory);
        rb->close(file);
    }
    note_fall_back();
    set_direction();
    take_memory_for_log();
    ui_log("texts %s: library %d, app %d bytes free %d",
           rb->global_settings->lang_file, library.part != NULL,
           app.part != NULL, (int)memory.size);
}

void ui_texts_load_again(void)
{
    const struct ui_text_table *app_texts = app.english;

    app.english = NULL;
    app.part = library.part = NULL;
    ui_texts_load(app_texts);
}

void ui_texts_stay_english(const struct ui_text_table *app_texts)
{
    app.english = app_texts;
    note_fall_back();
}

#ifdef UI_WHOLE_ENGLISH
bool ui_texts_fall_back(void)
{
    return falls_back;
}
#endif

void *ui_plugin_memory(size_t *size)
{
    if (!memory.start)
        take_plugin_buffer();
    *size = memory.size;
    return memory.start;
}

#ifdef SIMULATOR
static const struct ui_texts_part *own_library, *own_app;

void ui_texts_give_back(void)
{
    library.part = own_library;
    app.part = own_app;
    set_direction();
}

void ui_texts_borrow(int file, struct ui_texts_memory room)
{
    static bool has_own;

    if (!has_own) {
        own_library = library.part;
        own_app = app.part;
        has_own = true;
    }
    read_both(file, &room);
    set_direction();
}
#endif

/* ---- giving them ---- */

static const struct text_set *set_of(int id)
{
    return id < UI_FIRST_APP_TEXT ? &library : &app;
}

static int index_in_set(int id)
{
    return id - (id < UI_FIRST_APP_TEXT ? UI_FIRST_LIBRARY_TEXT
                                        : UI_FIRST_APP_TEXT);
}

static bool wants_english;

void ui_texts_use_english(bool yes)
{
    wants_english = yes;
}

/* NULL: English has to do, or is to be spoken */
static const char *translated(int id)
{
    const struct ui_texts_part *part = set_of(id)->part;

    if (!part || wants_english || ui_is_read())
        return NULL;
    return ui_texts_part_text(part, index_in_set(id));
}

/* The library has its texts in an app without any, too */
static const char *english(int id)
{
    return ui_english_text(id < UI_FIRST_APP_TEXT ? &ui_texts : app.english,
                           index_in_set(id));
}

#ifdef UI_WHOLE_ENGLISH
/* NULL: the app or the library doesn't take it */
static const char *english_rockbox_text(const struct ui_rockbox_texts *texts,
                                        int id)
{
    const char *text = texts->english;

    for (int i = 0; i < texts->count; i++) {
        if (texts->ids[i] == id)
            return text;
        text += rb->strlen(text) + 1;
    }
    return NULL;
}

static const char *whole_english(int id)
{
    const char *text = NULL;

    if (falls_back)
        text = english_rockbox_text(&app.english->rockbox, id);
    if (falls_back && !text)
        text = english_rockbox_text(&ui_texts.rockbox, id);
    return text;
}
#else
#define whole_english(id) NULL
#endif

static const char *rockbox_text(int id)
{
    const char *text = ui_try_rockbox_text(id);

    if (!text)
        text = whole_english(id);
    return text ? text : (const char *)rb->str(id);
}

const char *ui_tr(int id)
{
    if (id < UI_FIRST_LIBRARY_TEXT)
        return ui_is_read() ? ui_speech_id(id) : rockbox_text(id);

    const char *text = translated(id);
    return text ? text : english(id);
}

#ifdef UI_WHOLE_ENGLISH
const char *ui_tr_id(int id)
{
    return falls_back ? ui_tr(id) : (const char *)ID2P(id);
}
#endif

void ui_tr_all(const char **texts, const ui_text_id *ids, int count)
{
    for (int i = 0; i < count; i++)
        texts[i] = ui_tr(ids[i]);
}

const char *ui_plural(int plural, unsigned number)
{
    const struct ui_texts_part *part = set_of(plural)->part;

    if (part) {
        const char *text =
            translated(plural + plural_form(part->plural_rule, number));
        if (text)
            return text;
    }
    return english(plural + plural_form(PLURAL_ONE_OTHER, number));
}

bool ui_texts_are_translated(void)
{
    return library.part || app.part;
}

#if UI_SPEECH
/* ---- a text on the screen, to be spoken ---- */

static const char *english_of(const struct text_set *set, const char *text)
{
    for (int i = 0; i < set->english->count; i++) {
        const char *in_english = ui_english_text(set->english, i);

        if (text == in_english || ui_texts_part_text(set->part, i) == text)
            return in_english;
    }
    return NULL;
}

const char *ui_spoken_text(const char *text)
{
    const char *in_english = app.part ? english_of(&app, text) : NULL;

    if (!in_english && library.part)
        in_english = english_of(&library, text);
    if (in_english)
        return in_english;
    for (int id = 0; id < LANG_LAST_INDEX_IN_ARRAY; id++)
        if ((const char *)rb->str(id) == text)
            return ui_speech_id(id);
    return NULL;
}
#endif
