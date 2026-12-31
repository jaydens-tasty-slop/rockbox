/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A viewer for the recorded games of a file: choosing the file, the list of
 * its games, one of them on its board, pages of text. What is particular to a
 * kind of game and its files is in a struct records_app: chess_games,
 * go_games. */
#ifndef GAME_RECORDS_H
#define GAME_RECORDS_H

#include "plugin.h"
#include "lib/ui/ui.h"
#include "../bluetooth/multiplayer/mp_board.h"
#include "text_file.h"
#include "plugintexts/game_records.h"

#define RECORDS_PLACES_MAX  361     /* of a board */
#define RECORDS_ENTRIES_MAX 4       /* of an app, in the game's menu */
#define RECORDS_PAGE_SIZE   2400
#define RECORDS_OWN_MAX     2       /* of an app's own_files */
#define RECORDS_NAME_SIZE   64

/* A game in the list */
struct records_row
{
    char first[32], second[32];         /* the players' names, may be empty */
    char name[RECORDS_NAME_SIZE];       /* of the game, without those */
    char year[5], occasion[RECORDS_NAME_SIZE], result[12];
    ui_text_id remark;                  /* instead of the occasion, or 0 */
};

/* What is said about the game after some of its moves. Made at each draw, for
 * its words are English then if the screen is read to be spoken. */
struct records_texts
{
    int room;                   /* px, for the line of moves */
    char earlier[48], latest[64];
    char spoken[176];           /* the last move, for speech */
    char caption[320];
    bool has_comment;           /* there is a page to read */
};

/* A file that games of Rockbox's write, offered while it is there */
struct records_own_file
{
    ui_text_id name;
    const char *path;
};

struct records_entry
{
    ui_text_id name;
    void (*run)(void);
};

/* Of the two players 0 has the light pieces, 1 the dark ones. A position is
 * how many moves were made (in chess), or nodes of the file passed (in go). */
struct records_app
{
    const char *name;           /* "chess games", for the simulator's log */
    const char *ending;         /* ".pgn" */
    const struct records_own_file *own_files;
    int own_count;

    /* The file's games. A step takes a millisecond or so. */
    struct text_index *index;
    void (*index_start)(uint32_t *starts, int room);
    void (*index_step)(void);
    void (*read_row)(uint32_t start, struct records_row *row);

    /* A game. It can be played through while it is still read. */
    void (*game_start)(uint32_t start);
    void (*game_step)(void);
    bool (*is_read)(void);
    int (*last_position)(void); /* so far */
    void (*set_position)(int position);
    void (*write_texts)(int position, struct records_texts *texts);
    bool (*read_comment)(int position, char *out, int size);
    bool (*has_long_texts)(void);   /* the caption needs a line more */
    void (*write_details)(struct text_writer *writer);
    void (*read_name)(int side, char *name, int size);
    bool dark_begins;
    bool has_notation;          /* the line of moves is signs like "Nf3", from
                                 * left to right in every language */

    struct mp_board *board;
    int (*place_look)(int place);   /* it is drawn again if this changes */
    void (*draw_board)(struct rect r);
    void (*name_colors)(void);      /* ui_use_colors() */

    /* What only some games have, or NULL */
    int (*taken)(int side);         /* pieces it has taken, to show */
    /* What a button in the middle says: NULL if this game needs none, "" if
     * there is nothing to choose here */
    const char *(*choice)(int position);
    void (*choose)(int position);

    const struct records_entry *entries;
    int entry_count;
};

/* ---- For the apps ---- */

#define RECORDS_BOARD_ID    1

/* The app's texts, in English. Each app has only its own and the shared ones,
 * so it includes plugintexts/game_records_english.h itself. */
extern const struct ui_text_table game_records_texts;

enum plugin_status records_run(const struct records_app *app,
                               const char *path);

extern struct text_file records_text;

/* Now, or as soon as the game is read as far as that */
void records_go_to(int position);

/* The board's own colours, for name_colors() */
ui_color records_wood(bool dark_square);

/* "Morphy" of "Morphy, Paul" */
void records_short_name(const char *name, char *out, int size);
/* "Unknown" of nothing */
const char *records_known_name(const char *name);
/* "1858, Paris" of two parts, either of which may be empty */
void records_write_parts(char *out, int size, const char *first,
                         const char *second);
/* "Event: Paris (1858)", if there is a value; `more` may be "" */
void records_write_line(struct text_writer *writer, int label,
                        const char *value, const char *more);

/* ---- Among the screens ---- */

extern const struct records_app *records_app;
extern const struct ui_screen records_list_screen, records_game_screen,
                              records_text_screen, records_go_to_screen;

/* How long a tick() may take, so that keys and touch are answered */
bool records_time_is_up(long since);
#define RECORDS_WORK_HZ     20

const char *records_file_name(void);
/* Rockbox's file browser, for another file: true if one was opened */
bool records_choose_file(void);
/* The own files that are there: their names behind the `count` entries, in
 * which there is room for RECORDS_OWN_MAX. Returns the new count. */
int records_add_own(const char **entries, int count);
/* The nth of those. true if it was opened */
bool records_open_own(int which);
/* The menu of every screen: its own entries, then Help, About and the rest */
int records_menu(const char *const *entries, int count);

/* "Morphy - Anderssen", or what else names the game */
void records_write_players(char *out, int size, const struct records_row *row,
                           int number);
/* Before the list shows a new file */
void records_list_reset(void);
/* The game it is at, also while another screen shows */
int records_list_selected(void);
void records_list_select(int index);
/* Before the game's screen shows: which one */
void records_game_open(int index);
/* A page of text to scroll through. `fill` writes records_page anew at each
 * draw; NULL if the text is the file's own and is there already. */
extern char records_page[RECORDS_PAGE_SIZE];
void records_show_page(int title, void (*fill)(void));

#endif /* GAME_RECORDS_H */
