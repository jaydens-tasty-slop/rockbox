/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The game's menu, and what it leads to: the kinds of puzzle, their settings
 * and the manual. All are Rockbox's own lists. */
#include "touch.h"
#include "stack.h"
#include "../help.h"
#include "../lz4tiny.h"
#include "lib/display_text.h"

#define MAX_CHOICES 24          /* what ui_choose() takes */
#define MAX_VALUE   128         /* a setting typed as text */

/* ---- names from the games ---- */

/* For free_names() */
static char *translated(const char *english)
{
    char text[GAME_TEXT_SIZE];

    translate_game_text(text, english);
    return dupstr(text);
}

static void free_names(char **names, int count)
{
    for (int i = 0; i < count; i++)
        sfree(names[i]);
}

/* The title is the game's too, or our own, which has none of its words */
static int choose_and_free(const char *title, char **names, int count,
                           int selected)
{
    char text[GAME_TEXT_SIZE];
    int chosen;

    translate_game_text(text, title);
    chosen = ui_choose(text, (const char *const *)names, count, selected);
    free_names(names, count);
    return chosen;
}

static void show_problem(const char *english)
{
    char text[GAME_TEXT_SIZE];

    translate_game_text(text, english);
    ui_splash(HZ * 2, text);
}

/* ---- the kinds of puzzle ---- */

static int choose_from(const struct preset_menu *kinds, const char *title)
{
    char *names[MAX_CHOICES];
    int count = MIN(kinds->n_entries, MAX_CHOICES), present = -1;

    for (int i = 0; i < count; i++) {
        names[i] = translated(kinds->entries[i].title);
        if (kinds->entries[i].params &&
            kinds->entries[i].id == midend_which_preset(puzzle))
            present = i;
    }
    return choose_and_free(title, names, count, present);
}

/* NULL: none was chosen */
static game_params *choose_kind(const struct preset_menu *kinds,
                                const char *title)
{
    int chosen;

    while ((chosen = choose_from(kinds, title)) >= 0) {
        const struct preset_menu_entry *entry = &kinds->entries[chosen];
        game_params *params = entry->params
            ? entry->params : choose_kind(entry->submenu, entry->title);

        if (params)
            return params;
    }
    return NULL;
}

/* true: back to the puzzle */
static bool choose_kind_and_play(void)
{
    game_params *params = choose_kind(midend_get_presets(puzzle, NULL),
                                      ui_tr(PUZZLES_GAME_TYPE));
    game_params *before;

    if (!params)
        return false;
    before = midend_get_params(puzzle);
    midend_set_params(puzzle, params);
    return accept_kind(puzzle, before, true) && new_puzzle();
}

/* ---- settings: a puzzle of one's own, and the game's preferences ---- */

/* The choice at an index in a list like ":Easy:Normal:Hard" */
static void choice_name(char *name, size_t size, const char *list, int index)
{
    const char *start = list + 1, *end;

    while (index-- > 0 && (end = strchr(start, list[0])))
        start = end + 1;
    end = strchr(start, list[0]);
    rb->strlcpy(name, start,
                MIN(size, end ? (size_t)(end - start) + 1 : size));
}

static int choice_count(const char *list)
{
    int count = 0;

    for (const char *c = list; *c; c++)
        count += *c == list[0];
    return count;
}

/* For free_names() */
static char *description(const config_item *item)
{
    char name[GAME_TEXT_SIZE], value[GAME_TEXT_SIZE], both[GAME_TEXT_SIZE];
    char choice[40];

    translate_game_text(name, item->name);
    /* those names are long: the answer first */
    if (item->type == C_BOOLEAN) {
        rb->snprintf(both, sizeof(both), "%s: %s",
                     ui_tr(item->u.boolean.bval ? LANG_SET_BOOL_YES
                                                : LANG_SET_BOOL_NO), name);
        return dupstr(both);
    }
    if (item->type == C_STRING)
        rb->strlcpy(value, item->u.string.sval, sizeof(value));
    else {
        choice_name(choice, sizeof(choice), item->u.choices.choicenames,
                    item->u.choices.selected);
        translate_game_text(value, choice);
    }
    rb->snprintf(both, sizeof(both), "%s: %s", name, value);
    return dupstr(both);
}

static bool is_whole_number(const char *text)
{
    for (const char *c = text; *c; c++)
        if (*c < '0' || *c > '9')
            return false;
    return *text;
}

static void change_text(config_item *item)
{
    char *text = snewn(MAX_VALUE, char);
    char name[GAME_TEXT_SIZE];
    int number = atoi(item->u.string.sval);
    bool changed;

    rb->strlcpy(text, item->u.string.sval, MAX_VALUE);
    if (is_whole_number(text)) {
        /* the games say what is too large only when they are asked */
        translate_game_text(name, item->name);
        changed = !rb->set_int(name, "", UNIT_INT, &number, NULL, 1, 0,
                               MAX(100, number * 2), NULL);
        rb->snprintf(text, MAX_VALUE, "%d", number);
    } else
        changed = rb->kbd_input(text, MAX_VALUE, NULL) >= 0;

    if (changed) {
        sfree(item->u.string.sval);
        item->u.string.sval = text;
    } else
        sfree(text);
}

static void change_choice(config_item *item)
{
    char *names[MAX_CHOICES], name[40];
    const char *list = item->u.choices.choicenames;
    int count = MIN(choice_count(list), MAX_CHOICES);

    for (int i = 0; i < count; i++) {
        choice_name(name, sizeof(name), list, i);
        names[i] = translated(name);
    }
    int chosen = choose_and_free(item->name, names, count,
                                 item->u.choices.selected);

    if (chosen >= 0)
        item->u.choices.selected = chosen;
}

static void change(config_item *item)
{
    if (item->type == C_STRING)
        change_text(item);
    else if (item->type == C_BOOLEAN)
        item->u.boolean.bval = !item->u.boolean.bval;
    else
        change_choice(item);
}

/* Every game has a preference about a keyboard's Ctrl key. (Only
 * preferences have a keyword; elsewhere it isn't set.) */
static bool is_shown(int which, const config_item *item)
{
    return which != CFG_PREFS || strcmp(item->kw, "one-key-shortcuts");
}

static bool has_preferences(void)
{
    char *title;
    config_item *items = midend_get_config(puzzle, CFG_PREFS, &title);
    bool found = false;

    for (config_item *item = items; item->type != C_END; item++)
        found = found || is_shown(CFG_PREFS, item);
    free_cfg(items);
    sfree(title);
    return found;
}

/* The names of what is shown, and which setting each is. Returns how many. */
static int list_settings(int which, config_item *items, char **names,
                         config_item **shown, int count)
{
    for (config_item *item = items; item->type != C_END; item++)
        if (is_shown(which, item) && count < MAX_CHOICES) {
            shown[count] = item;
            names[count++] = description(item);
        }
    return count;
}

/* Show the settings until they are left or, with `done` as the first entry,
 * that is chosen and the game accepts them: then true */
static bool edit_settings(int which, const char *title, const char *done)
{
    char *names[MAX_CHOICES];
    config_item *shown[MAX_CHOICES];
    char *games_title;
    config_item *items = midend_get_config(puzzle, which, &games_title);
    int first = done ? 1 : 0, chosen = 0;
    bool accepted = false;

    names[0] = (char *)done;
    while (!accepted) {
        int count = list_settings(which, items, names, shown, first);

        chosen = ui_choose(title, (const char *const *)names, count, chosen);
        free_names(names + first, count - first);
        if (chosen < 0)
            break;
        if (chosen >= first)
            change(shown[chosen]);
        if (chosen < first || !done) {
            const char *problem = midend_set_config(puzzle, which, items);
            if (problem)
                show_problem(problem);
            accepted = done && !problem;
        }
    }
    free_cfg(items);
    sfree(games_title);
    return accepted;
}

/* ---- the manual ---- */

/* The text is words with a 0 after each; a second 0 ends a line, and is a
 * word of its own to display_text() */
static int find_words(char *text, char **words)
{
    int count = 0;
    bool after_word = false;

    words[count++] = text;
    for (int i = 1; i < help_text_len; i++) {
        bool ends_line = !text[i] && after_word;
        bool starts_word = text[i] && after_word;

        if (ends_line || starts_word)
            words[count++] = text + i;
        if (!ends_line)
            after_word = !text[i];
    }
    return count;
}

static void show_manual(void)
{
    char *text = snewn(help_text_len, char);
    char **words = snewn(help_text_words, char *);

    LZ4_decompress_tiny(help_text, text, help_text_len);
    find_words(text, words);
    ui_show_words(help_text_words, words, help_text_style);
    sfree(words);
    sfree(text);
}

/* ---- the menu ---- */

enum menu_entry {
    ENTRY_RESUME, ENTRY_NEW, ENTRY_KIND, ENTRY_CUSTOM, ENTRY_RESTART,
    ENTRY_HINT, ENTRY_PENCIL_ALL, ENTRY_SOLVE, ENTRY_PREFERENCES,
    ENTRY_MANUAL, ENTRIES
};

static const ui_text_id entry_names[ENTRIES] = {
    [ENTRY_RESUME]      = PUZZLES_RESUME,
    [ENTRY_NEW]         = PUZZLES_NEW,
    [ENTRY_KIND]        = PUZZLES_GAME_TYPE,
    [ENTRY_CUSTOM]      = PUZZLES_CUSTOM_TYPE,
    [ENTRY_RESTART]     = PUZZLES_RESTART,
    [ENTRY_HINT]        = PUZZLES_HINT,
    [ENTRY_PENCIL_ALL]  = PUZZLES_PENCIL_ALL,
    [ENTRY_SOLVE]       = PUZZLES_SOLVE,
    [ENTRY_PREFERENCES] = PUZZLES_PREFERENCES,
    [ENTRY_MANUAL]      = PUZZLES_MANUAL,
};

static bool is_offered(enum menu_entry entry)
{
    switch (entry) {
    case ENTRY_RESUME:
    case ENTRY_RESTART:
        return have_puzzle;
    case ENTRY_KIND:
        return midend_get_presets(puzzle, NULL)->n_entries > 0;
    case ENTRY_CUSTOM:
        return thegame.can_configure;
    case ENTRY_HINT:
        return have_puzzle && game_input()->flags & GAME_HAS_HINT;
    case ENTRY_PENCIL_ALL:
        return have_puzzle && game_input()->flags & GAME_PENCIL;
    case ENTRY_SOLVE:
        return have_puzzle && thegame.can_solve;
    case ENTRY_PREFERENCES:
        return has_preferences();
    case ENTRY_MANUAL:
        return help_text_valid;
    default:
        return true;
    }
}

static void solve(void)
{
    const char *problem = midend_solve(puzzle);
    char text[GAME_TEXT_SIZE];

    if (problem) {
        translate_game_text(text, problem);
        ui_toast(text);
    }
}

static void restart(void)
{
    midend_restart_game(puzzle);
}

/* true: back to the puzzle. The kinds of puzzle are tried with this one
 * saved, in case memory runs out. */
static bool do_entry(enum menu_entry entry)
{
    game_params *before;

    switch (entry) {
    case ENTRY_NEW:
        save_puzzle();
        return new_puzzle();
    case ENTRY_KIND:
        save_puzzle();
        return choose_kind_and_play();
    case ENTRY_CUSTOM:
        save_puzzle();
        before = midend_get_params(puzzle);
        if (!accept_kind(puzzle, before,
                         edit_settings(CFG_SETTINGS,
                                       ui_tr(PUZZLES_CUSTOM_TYPE),
                                       ui_tr(PUZZLES_PLAY_THIS))))
            return false;
        return new_puzzle();
    case ENTRY_RESTART:
        play(restart);
        return true;
    case ENTRY_HINT:
        send_to_game(0, 0, 'h');
        return true;
    case ENTRY_PENCIL_ALL:
        send_to_game(0, 0, 'M');
        return true;
    case ENTRY_SOLVE:
        play_long(ui_tr(PUZZLES_SOLVING), solve);
        return true;
    case ENTRY_PREFERENCES:
        edit_settings(CFG_PREFS, ui_tr(PUZZLES_PREFERENCES), NULL);
        return false;
    case ENTRY_MANUAL:
        show_manual();
        return false;
    default:
        return true;
    }
}

#define HELP_SIZE 1800          /* Arabic's letters have two bytes */

/* To be freed */
static char *how_to_play(void)
{
    char *text = snewn(HELP_SIZE, char);

    ui_format(text, HELP_SIZE, ui_tr(PUZZLES_HELP), ui_tr(PUZZLES_GOAL),
              ui_tr(PUZZLES_HOW),
              game_input()->second ? ui_tr(PUZZLES_HELP_SECOND) : "");
    return text;
}

static bool is_over(void)
{
    return have_puzzle && midend_status(puzzle) != 0;
}

/* Returns the number of entries */
static int list_entries(enum menu_entry *offered, const char **names)
{
    int count = 0;

    for (int entry = 0; entry < ENTRIES; entry++)
        if (is_offered(entry)) {
            names[count] = ui_tr(entry_names[entry]);
            offered[count++] = entry;
        }
    return count;
}

void game_menu(bool leaving)
{
    enum menu_entry offered[ENTRIES];
    const char *names[ENTRIES];
    int selected = 0, chosen;
    char *help;

    if (is_over())
        selected = 1;                           /* New game */

    struct ui_app_menu menu = {
        .title = thegame.name, .entries = names,
        .about = ui_tr(PUZZLES_ABOUT), .selected = &selected,
    };
    do {
        menu.count = list_entries(offered, names);
        menu.help = help = how_to_play();
        chosen = ui_app_menu(&menu);
        sfree(help);            /* a new puzzle empties the heap */
    } while (chosen >= 0 && !do_entry(offered[chosen]));

    if (have_puzzle)
        board_screen_changed();         /* also for another look */
    if (chosen == UI_MENU_LEFT && (leaving || !have_puzzle))
        ui_quit();
}
