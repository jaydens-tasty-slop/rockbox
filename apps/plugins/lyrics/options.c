/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "options.h"
#include "follows_music.h"
#include "rbunicode.h"
#include "lang.h"
#include "lib/configfile.h"
#include "lib/ui/ui.h"
#include "plugintexts/lyrics.h"

#define OPTIONS_FILE "lrcplayer.cfg"
#define MAX_ACTIONS  4

struct options options;
static struct options saved;

static const struct configdata file_entries[] = {
    { TYPE_INT, 0, 2, { .int_p = &options.text_size }, "text size", NULL },
    { TYPE_INT, 0, 2, { .int_p = &options.align }, "align", NULL },
    { TYPE_INT, 0, 2, { .int_p = &options.fill }, "fill", NULL },
    { TYPE_BOOL, 0, 1, { .bool_p = &options.keep_awake }, "backlight on",
      NULL },
    { TYPE_BOOL, 0, 1, { .bool_p = &options.read_tags }, "read id3", NULL },
    { TYPE_INT, -1, NUM_CODEPAGES - 1, { .int_p = &options.encoding },
      "encoding", NULL },
    { TYPE_STRING, 0, sizeof(options.folder), { .string = options.folder },
      "lrc directory", NULL },
    { TYPE_BOOL, 0, 1, { .bool_p = &options.introduced }, "introduced",
      NULL },
};

void options_load(void)
{
    rb->memset(&options, 0, sizeof(options));   /* it is compared later */
    options.text_size = 1;
    options.align = UI_CENTER;
    options.fill = FILL_WORDS;
    options.keep_awake = true;
    options.read_tags = true;
    options.encoding = -1;
    rb->strcpy(options.folder, "/Lyrics");
    configfile_load(OPTIONS_FILE, file_entries, ARRAYLEN(file_entries), 0);
    saved = options;
}

void options_save(void)
{
    if (!rb->memcmp(&saved, &options, sizeof(options)))
        return;
    configfile_save(OPTIONS_FILE, file_entries, ARRAYLEN(file_entries), 0);
    saved = options;
}

/* ---- the settings ---- */

#define MAX_NAMES 3
static const ui_text_id size_names[] = {
    LYRICS_SIZE_SMALL, LYRICS_SIZE_MEDIUM, LYRICS_SIZE_LARGE,
};
static const ui_text_id align_names[] = {
    LANG_LEFT, LYRICS_CENTRE, LANG_RIGHT,
};
static const ui_text_id fill_names[] = {
    LANG_OFF, LYRICS_FILL_WORDS, LYRICS_FILL_LINES,
};
static const ui_text_id yes_no[] = { LANG_SET_BOOL_NO, LANG_SET_BOOL_YES };

static void choose(int title, const ui_text_id *names, int count, int *value)
{
    const char *texts[MAX_NAMES];
    int chosen;

    ui_tr_all(texts, names, count);
    chosen = ui_choose(ui_tr(title), texts, count, *value);
    if (chosen >= 0)
        *value = chosen;
}

static void choose_yes_no(int title, bool *value)
{
    int chosen = *value;

    choose(title, yes_no, 2, &chosen);
    *value = chosen;
}

static void choose_encoding(void)
{
    const char *names[NUM_CODEPAGES + 1] = { ui_tr(LYRICS_PLAYERS_ENCODING) };
    int chosen;

    for (int i = 0; i < NUM_CODEPAGES; i++)
        names[i + 1] = rb->get_codepage_name(i);
    chosen = ui_choose(ui_tr(LYRICS_ENCODING), names, ARRAYLEN(names),
                       options.encoding + 1);
    if (chosen >= 0)
        options.encoding = chosen - 1;
}

static void edit_folder(void)
{
    char folder[sizeof(options.folder)];

    rb->strcpy(folder, options.folder);
    if (ui_edit_text(folder, sizeof(folder)))
        rb->strcpy(options.folder, folder);
}

enum setting {
    SETTING_SIZE, SETTING_ALIGN, SETTING_FOLDER, SETTING_ENCODING,
    SETTING_TAGS,
    SETTING_FILL, SETTING_AWAKE,        /* only for following the music */
    SETTING_COUNT
};

static void change(enum setting setting)
{
    switch (setting) {
    case SETTING_SIZE:
        choose(LYRICS_TEXT_SIZE, size_names, 3, &options.text_size);
        break;
    case SETTING_ALIGN:
        choose(LYRICS_ALIGNMENT, align_names, 3, &options.align);
        break;
    case SETTING_FILL:
        choose(LYRICS_FILL_WITH_COLOUR, fill_names, 3, &options.fill);
        break;
    case SETTING_AWAKE:
        choose_yes_no(LYRICS_SCREEN_STAYS_ON, &options.keep_awake);
        break;
    case SETTING_FOLDER:
        edit_folder();
        break;
    case SETTING_ENCODING:
        choose_encoding();
        break;
    default:
        choose_yes_no(LYRICS_IN_TAGS, &options.read_tags);
        break;
    }
}

static const char *setting_value(enum setting setting)
{
    switch (setting) {
    case SETTING_SIZE:     return ui_tr(size_names[options.text_size]);
    case SETTING_ALIGN:    return ui_tr(align_names[options.align]);
    case SETTING_FILL:     return ui_tr(fill_names[options.fill]);
    case SETTING_AWAKE:    return ui_tr(yes_no[options.keep_awake]);
    case SETTING_FOLDER:   return options.folder;
    case SETTING_ENCODING: return options.encoding < 0
                                ? ui_tr(LYRICS_PLAYERS_ENCODING)
                                : rb->get_codepage_name(options.encoding);
    default:               return ui_tr(yes_no[options.read_tags]);
    }
}

static const ui_text_id setting_names[SETTING_COUNT] = {
    [SETTING_SIZE] = LYRICS_TEXT_SIZE, [SETTING_ALIGN] = LYRICS_ALIGNMENT,
    [SETTING_FILL] = LYRICS_FILL, [SETTING_AWAKE] = LYRICS_SCREEN_STAYS_ON,
    [SETTING_FOLDER] = LYRICS_FOLDER, [SETTING_ENCODING] = LYRICS_ENCODING,
    [SETTING_TAGS] = LYRICS_IN_TAGS,
};

/* ---- the menu ---- */

int options_menu(const char *const *actions, int action_count)
{
    static char labels[SETTING_COUNT][72];
    static int selected;
    const int count = FOLLOWS_MUSIC ? SETTING_COUNT : SETTING_FILL;
    const char *entries[MAX_ACTIONS + SETTING_COUNT];
    const struct ui_app_menu menu = {
        .title = ui_tr(LYRICS_NAME), .entries = entries,
        .count = action_count + count, .help = ui_tr(LYRICS_HELP),
#if FOLLOWS_MUSIC
        .help_part = ui_tr(LYRICS_FOLLOW_HELP),
#else
        .help_part = ui_tr(LYRICS_ONLY_READ_HELP),
#endif
        .selected = &selected,
    };
    int chosen;

    memcpy(entries, actions, action_count * sizeof(entries[0]));
    do {
        for (int i = 0; i < count; i++) {
            rb->snprintf(labels[i], sizeof(labels[i]), "%s: %s",
                         ui_tr(setting_names[i]), setting_value(i));
            entries[action_count + i] = labels[i];
        }
        chosen = ui_app_menu(&menu);
        if (chosen >= action_count)
            change(chosen - action_count);
    } while (chosen >= action_count);
    return chosen;
}
