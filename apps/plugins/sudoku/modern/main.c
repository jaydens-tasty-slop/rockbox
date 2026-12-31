/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Starting and leaving, the menu and the settings. */
#include "app.h"
#include "game.h"
#include "../generator.h"
#include "lang.h"
#include "lib/configfile.h"
#include "lib/ui/ui_saved.h"
#include "plugintexts/sudoku.h"
#include "plugintexts/sudoku_english.h"

/* A puzzle that was being entered when the app was left */
#define DRAFT_FILE PLUGIN_GAMES_DATA_DIR "/sudoku_draft.ss"

/* ---- settings: the file the old Sudoku wrote, and one line more ---- */

struct settings settings = { .show_marks = 1, .tidy_marks = 1 };

static const char settings_file[] = "sudoku.cfg";
static char *number_values[] = { "black", "coloured" };
static char *mark_values[] = { "hide", "show" };
static char *tidy_values[] = { "off", "on" };

static struct configdata settings_data[] = {
    { TYPE_ENUM, 0, 2, { .int_p = &settings.coloured_numbers }, "numbers",
      number_values },
    { TYPE_ENUM, 0, 2, { .int_p = &settings.show_marks }, "markings",
      mark_values },
    { TYPE_ENUM, 0, 2, { .int_p = &settings.tidy_marks }, "tidy",
      tidy_values },
};

static void change_settings(void)
{
    static const ui_text_id names[] = {
        SUDOKU_COLOURED_NUMBERS, SUDOKU_SHOW_MARKS, SUDOKU_TIDY_MARKS,
    };
    int *const values[] = { &settings.coloured_numbers, &settings.show_marks,
                            &settings.tidy_marks };
    static char lines[ARRAYLEN(names)][64];
    const char *options[ARRAYLEN(names)];
    int chosen = 0;

    do {
        for (unsigned i = 0; i < ARRAYLEN(names); i++) {
            rb->snprintf(lines[i], sizeof(lines[i]),
                         ui_tr(*values[i] ? SUDOKU_SETTING_YES
                                          : SUDOKU_SETTING_NO),
                         ui_tr(names[i]));
            options[i] = lines[i];
        }
        chosen = ui_choose(ui_tr(LANG_SETTINGS), options, ARRAYLEN(names),
                           chosen);
        if (chosen >= 0)
            *values[chosen] = !*values[chosen];
    } while (chosen >= 0);
    configfile_save(settings_file, settings_data, ARRAYLEN(settings_data), 0);
}

/* ---- puzzles ---- */

/* The generator names the difficulty in English */
static ui_text_id difficulty_text(const char *difficulty)
{
    static const struct { const char *name; ui_text_id text; } levels[] = {
        { "very easy", SUDOKU_LEVEL_VERY_EASY },
        { "easy", SUDOKU_LEVEL_EASY },
        { "medium", SUDOKU_LEVEL_MEDIUM },
        { "hard", SUDOKU_LEVEL_HARD },
    };

    for (unsigned i = 0; i < ARRAYLEN(levels); i++)
        if (!rb->strcmp(difficulty, levels[i].name))
            return levels[i].text;
    return SUDOKU_LEVEL_FIENDISH;
}

static bool make_puzzle(void)
{
    static struct sudoku_state_t made;
    char *difficulty;
    bool complete;

    ui_splash(0, ui_tr(SUDOKU_MAKING));
    made = game;
    ui_boost_cpu(true);
    complete = sudoku_generate_board(&made, &difficulty);
    ui_boost_cpu(false);
    if (!complete)
        return false;

    game_clear();
    memcpy(game.startboard, made.startboard, sizeof(game.startboard));
    memcpy(game.currentboard, made.currentboard, sizeof(game.currentboard));
    game_keep_copy();
    board_screen_reset();
    ui_toast(ui_tr(difficulty_text(difficulty)));
    return true;
}

static void enter_puzzle(void)
{
    if (!game_save(game.filename) &&
        !ui_confirm(ui_tr(SUDOKU_LEAVE_UNSAVED)))
        return;
    if (!game_load(DRAFT_FILE))
        game_clear();
    rb->strlcpy(game.filename, GAME_FILE, sizeof(game.filename));
    game.editmode = 1;
    board_screen_reset();
    ui_toast(ui_tr(game_is_unread(DRAFT_FILE) ? SUDOKU_DRAFT_UNREAD
                                              : SUDOKU_WHEN_DONE));
}

/* In the menu, where a toast would not be seen */
static bool entered_puzzle_is_good(void)
{
    static struct sudoku_state_t solution;

    if (game_givens_conflict()) {
        ui_splash(HZ * 2, ui_tr(SUDOKU_NUMBER_TWICE));
        return false;
    }
    solution = game;
    return sudoku_solve_board(&solution) ||
           ui_confirm(ui_tr(SUDOKU_PLAY_UNSOLVABLE));
}

/* At the top of the card, where Files shows it. */
static bool choose_name(void)
{
    static char name[MAX_PATH];

    rb->create_numbered_filename(name, "", "sudoku_", ".ss", 2
                                 IF_CNFN_NUM_(, NULL));
    if (!ui_edit_text(name, sizeof(name)))
        return false;
    if (rb->file_exists(name) && !ui_confirm(ui_tr(SUDOKU_REPLACE_FILE)))
        return false;
    rb->strlcpy(game.filename, name, sizeof(game.filename));
    return true;
}

static bool play_entered_puzzle(bool ask_for_name)
{
    if (!entered_puzzle_is_good())
        return false;
    if (ask_for_name && !choose_name())
        return false;
    if (!game_save(game.filename)) {
        ui_splash(HZ * 2, ui_tr(SUDOKU_NOT_SAVED));
        return false;
    }
    if (ask_for_name)
        rb->reload_directory();
    rb->remove(DRAFT_FILE);
    game.editmode = 0;
    game_forget_moves();
    game_keep_copy();
    board_screen_reset();
    return true;
}

static void save_game(void)
{
    bool saved = game_save(game.filename);

    if (saved)
        game_keep_copy();
    ui_toast(ui_tr(saved ? SUDOKU_SAVED : SUDOKU_NOT_SAVED));
}

/* ---- the menu ---- */

enum menu_choice {
    PLAY_ENTERED, SAVE_ENTERED, RESUME, NEW, FILL_MARKS, START_AGAIN, SOLVE,
    SAVE, BACK_TO_SAVED, ENTER, SETTINGS,
};

struct menu_entry { ui_text_id name; enum menu_choice id; };

static const struct menu_entry playing_entries[] = {
    { SUDOKU_RESUME, RESUME },
    { SUDOKU_NEW_PUZZLE, NEW },
    { SUDOKU_FILL_MARKS, FILL_MARKS },
    { SUDOKU_START_AGAIN, START_AGAIN },
    { SUDOKU_SOLVE, SOLVE },
    { LANG_SAVE, SAVE },
    { SUDOKU_BACK_TO_SAVED, BACK_TO_SAVED },
    { SUDOKU_ENTER_PUZZLE, ENTER },
    { LANG_SETTINGS, SETTINGS },
};

static const struct menu_entry entering_entries[] = {
    { SUDOKU_CONTINUE_ENTERING, RESUME },
    { SUDOKU_PLAY_ENTERED, PLAY_ENTERED },
    { SUDOKU_SAVE_AND_PLAY, SAVE_ENTERED },
    { SUDOKU_NEW_PUZZLE, NEW },
    { LANG_SETTINGS, SETTINGS },
};

/* true: back to the board */
static bool do_entry(enum menu_choice id)
{
    switch (id) {
    case PLAY_ENTERED:  return play_entered_puzzle(false);
    case SAVE_ENTERED:  return play_entered_puzzle(true);
    case NEW:           return make_puzzle();
    case FILL_MARKS:    game_fill_marks(); break;
    case START_AGAIN:   game_start_again(); break;
    case SAVE:          save_game(); break;
    case BACK_TO_SAVED: game_restore_copy(); break;
    case ENTER:         enter_puzzle(); break;
    case SETTINGS:      change_settings(); return false;
    case SOLVE:
        if (!game_solve())
            ui_toast(ui_tr(SUDOKU_NO_SOLUTION));
        break;
    default:            break;
    }
    return true;
}

void app_menu(void)
{
    const struct menu_entry *entries = game.editmode ? entering_entries
                                                : playing_entries;
    int count = game.editmode ? ARRAYLEN(entering_entries)
                              : ARRAYLEN(playing_entries);
    const char *names[ARRAYLEN(playing_entries)];
    int selected = !game.editmode && game_is_solved() ? 1 : 0, chosen;

    for (int i = 0; i < count; i++)
        names[i] = ui_tr(entries[i].name);

    struct ui_app_menu menu = {
        .title = ui_tr(SUDOKU_NAME), .entries = names, .count = count,
        .help = ui_tr(SUDOKU_HELP), .about = ui_tr(SUDOKU_ABOUT),
        .selected = &selected,
    };
    do
        chosen = ui_app_menu(&menu);
    while (chosen >= 0 && !do_entry(entries[chosen].id));
}

/* ---- starting and leaving ---- */

static void leave(enum plugin_status status)
{
    const char *path = game.editmode ? DRAFT_FILE : game.filename;
    bool may_speak = status != PLUGIN_USB_CONNECTED &&
                     status != PLUGIN_POWEROFF && !game_is_unread(path);

    if (!game_save(path) && may_speak)
        ui_splash(HZ * 3, ui_tr(SUDOKU_CARD_FULL));
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app sudoku = {
        .name = "sudoku", .first = &board_screen, .leave = leave,
        .texts = &sudoku_texts,
    };

    configfile_load(settings_file, settings_data, ARRAYLEN(settings_data), 0);
    ui_saved_take_over(GAME_FILE, "~");
    ui_saved_take_over(DRAFT_FILE, "~");
    ui_texts_load(sudoku.texts);        /* for what is said before ui_run() */
    if (parameter && !game_load(parameter)) {
        ui_splash(HZ * 2, ui_tr(SUDOKU_NOT_A_SUDOKU));
        return PLUGIN_ERROR;
    }
    if (!parameter && !game_load(GAME_FILE)) {
        if (game_is_unread(GAME_FILE))
            ui_splash(HZ * 4, ui_tr(SUDOKU_LAST_GAME_UNREAD));
        game_load_default();
    }
    board_screen_reset();
    return ui_run(&sudoku);
}
