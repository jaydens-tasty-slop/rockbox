/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Texts in the player's language. An app has its own in lang/english.lang,
 * translated beside it in deutsch.lang and so on, in the format of the core's.
 * The build makes the ids from it (tools/plugin_texts.pl). README.md says how
 * an app gets its texts. */
#ifndef PLUGIN_UI_TEXTS_H
#define PLUGIN_UI_TEXTS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* A player on which an app may lack the memory for its translation: there it
 * has the English of Rockbox's own texts with it, to be in English as a whole.
 * Some 400 bytes in each app, which a dev build needs for its tools: there
 * such an app has Rockbox's own texts in the player's language. */
#if (defined(YP3_SL6801_T28M) || (defined(SL6801_CHIP) && SL6801_CHIP == 6806)) \
    && !defined(YP3_DEV)
#define UI_WHOLE_ENGLISH
#endif

/* Below these are Rockbox's own ids, LANG_... of lang.h */
enum { UI_FIRST_LIBRARY_TEXT = 0x2000, UI_FIRST_APP_TEXT = 0x4000 };

typedef uint16_t ui_text_id;            /* in tables */

#ifdef UI_WHOLE_ENGLISH
/* Rockbox's own texts that an app takes, in English. A plugin can read them
 * only in the player's language, and an app may have to be in English there. */
struct ui_rockbox_texts {
    int count;
    const uint16_t *ids;
    const char *english;        /* one after the other, each with a NUL */
};
#endif

/* A set of texts in English. The build makes it, in plugintexts/APP_english.h,
 * which one file of the app includes. */
struct ui_text_table {
    uint32_t key;               /* changes with any id or text */
    int count;
    const uint16_t *offsets;    /* in `english`, where each starts */
    const char *english;
    /* ui_texts_load(). Only by this is it in an app: one without texts of its
     * own is in English and has no use for it. The library's has NULL. */
    void (*load)(const struct ui_text_table *app_texts);
#ifdef UI_WHOLE_ENGLISH
    struct ui_rockbox_texts rockbox;
#endif
};

/* The text in the player's language, else in English. An app without room for
 * its translation is in English as a whole, Rockbox's own ids too. It stays
 * valid while the app runs. Rockbox's own ids do too: take those where the
 * meaning is the same, for people have translated them and they can be spoken.
 * In draw() it is English when the screen is read to be spoken, so make a text
 * with values in it there, or once more there `if (ui_is_read())`. */
const char *ui_tr(int id);
/* One of Rockbox's own for rb->splash() and its other screens, which can say it
 * when they get its id: so instead of ID2P() */
#ifdef UI_WHOLE_ENGLISH
const char *ui_tr_id(int id);
#else
#define ui_tr_id(id) ID2P(id)
#endif
/* The texts of a table of ids: for ui_choose(), ui_segments() and menus */
void ui_tr_all(const char **texts, const ui_text_id *ids, int count);

/* true: the app's and the library's texts are in English until `false`, for a
 * file that others are to read. Rockbox's own ids aren't: leave them out there. */
void ui_texts_use_english(bool yes);

/* The form of a plural that goes with the number: "%d lap", "%d laps". The
 * English file has the forms NAME_ONE, _TWO, _FEW, _MANY and _OTHER, in this
 * order (the middle three as _OTHER); `plural` is NAME. */
const char *ui_plural(int plural, unsigned number);

/* Put values in a text: "{1} of {2}". A translation may have them in another
 * order, which printf's %s can't. More than one value: use this.
 *
 *     ui_format(text, sizeof(text), ui_tr(NOTES_PLACE), number, name); */
#define ui_format(out, size, format, ...) \
    ui_format_values(out, size, format, \
                     (const char *const[]){ __VA_ARGS__ }, \
                     (int)(sizeof((const char *const[]){ __VA_ARGS__ }) / \
                           sizeof(const char *)))
void ui_format_values(char *out, size_t size, const char *format,
                      const char *const *values, int count);

/* Load the app's and the library's texts in the player's language. ui_run()
 * does it with the app's `texts`. An app that asks for the plugin buffer before
 * that calls it first. */
void ui_texts_load(const struct ui_text_table *app_texts);
/* The same after the plugin buffer was lent to another program, as to an
 * overlay. The texts are where they were; a pointer to one from before is good
 * unless they can't be read any more: then the app is in English. */
void ui_texts_load_again(void);
/* The build takes this in its place in an app without the memory for a
 * translation, which has "#define TEXTS_STAY_ENGLISH" before it includes its
 * plugintexts/APP_english.h. Then the app has no part of the loader. */
void ui_texts_stay_english(const struct ui_text_table *app_texts);
/* Is the app in English on a player that isn't? */
#ifdef UI_WHOLE_ENGLISH
bool ui_texts_fall_back(void);
#else
static inline bool ui_texts_fall_back(void) { return false; }
#endif
/* What the plugin buffer has free beside those: in an app with texts this
 * takes the place of rb->plugin_get_buffer() */
void *ui_plugin_memory(size_t *size);

#endif
