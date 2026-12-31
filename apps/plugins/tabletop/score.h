/* SPDX-License-Identifier: GPL-2.0-or-later */
/* How the screens of the Scoreboard open each other, and what they share. */
#ifndef SCORE_H
#define SCORE_H

#include "lib/ui/ui.h"
#include "score_state.h"
#include "plugintexts/tabletop.h"

/* Always at the bottom of the stack */
extern const struct ui_screen home_screen;

/* Each of these puts its screen on top. The first two go on with the game
 * there is, or set up a new one. */
void darts_open(void);
void game_open(void);

/* New games; on the screen of the old one they take its place */
void darts_setup_open(void);
void game_setup_open(void);
void darts_play_open(void);
void game_play_open(void);

/* The players and their names. While a game goes on they can only be given
 * other names. */
void names_open(struct names *names, uint8_t *count, bool is_playing);

/* What everybody has thrown, and every step of the other game */
void darts_table_open(void);
void game_steps_open(void);

/* A number to type, and what can be done with it: one or two actions, the
 * last the main one. The number comes after `label`: "Add 37". */
struct number_action {
    ui_text_id label;           /* before a number is typed: "Add" */
    ui_text_id label_number;    /* after it: "Add %d" */
    void (*run)(int number);
};
struct number_question {
    int player;                 /* of the other game, whose name is the
                                 * title; -1: `title` is */
    ui_text_id title;
    ui_text_id detail;          /* a line over the number, with %ld or not */
    long detail_value;
    int most;
    struct number_action actions[2];
    int action_count;
};
void number_open(const struct number_question *question);

/* A menu with `entries` first; returns the one chosen, or -1 */
int score_menu(const char *title, const char *const *entries, int count);

/* A list of settings, each a target with a name and a value */
struct setting {
    ui_text_id name;
    void (*read)(char *value, size_t size);
    void (*change)(void);
};
void settings_draw(struct rect area, const struct setting *settings,
                   int count, int first_id);

/* Name, large number and a line under it, in a card that stands out when it
 * is this player's turn. `stars` are shown as a number beside the name. */
struct score_card {
    const char *name, *detail;
    int score, stars;
    bool is_active;
};
void score_card_draw(struct rect r, const struct score_card *card, int id);

/* The player's name to show: as stored, but the usual one, which is in the
 * file in English, in the player's language. `shown` may hold it. */
const char *player_name(char shown[NAME_SIZE], const struct names *names,
                        int player);
/* Points for three darts, given in tenths: "45.3" */
void write_average(char text[8], int tenths);


#endif
