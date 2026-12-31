/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The first screen: darts or any other game, and how each of them stands. */
#include "score.h"

enum { ID_DARTS = 1, ID_GAME };

/* ---- how they stand ---- */

/* "Anna 121, Ben 40", as many as the line has room for */
static void write_scores(char *text, size_t size, const struct names *names,
                         int players, int (*score)(int player))
{
    static char before[120];
    char entry[NAME_SIZE + 8], name[NAME_SIZE];

    text[0] = '\0';
    for (int i = 0; i < players; i++) {
        rb->snprintf(entry, sizeof(entry), "%s %d",
                     player_name(name, names, i), score(i));
        if (i == 0) {
            rb->strlcpy(text, entry, size);
            continue;
        }
        rb->strlcpy(before, text, sizeof(before));
        ui_format(text, size, ui_tr(TABLETOP_LIST), before, entry);
    }
}

static int darts_left(int player)
{
    return state.darts.table.players[player].left;
}

static int game_score(int player)
{
    return state.game.table.scores[player];
}

/* ---- drawing ---- */

static void draw_choice(struct rect r, const char *name, const char *detail,
                        const char *scores, int id)
{
    int height = ui_metrics.text * 3 + ui_metrics.gap;

    ui_card(r, id);
    r = rect_inset(r, ui_metrics.gap * 3 / 2, 0);
    if (r.h < height && ui_has_large_font()) {      /* the points go first */
        if (scores)
            detail = scores;
        scores = NULL;
        height = MIN(r.h, ui_metrics.text * 2 + ui_metrics.gap);
    }
    r = rect_centered(r, r.w, height);
    ui_text(rect_cut_top(&r, ui_metrics.text), name, ui_colors.text, UI_LEFT);
    rect_cut_top(&r, ui_metrics.gap);
    ui_text(rect_cut_top(&r, ui_metrics.text), detail, ui_colors.text_dim,
            UI_LEFT);
    if (scores)
        ui_text(r, scores, ui_colors.accent, UI_LEFT);
}

static void draw(void)
{
    struct rect area = ui_screen_area();
    char scores[120], detail[64], start[8], leg[8];

    ui_header(&area, ui_tr(TABLETOP_SCOREBOARD), true);
    rect_cut_bottom(&area, UI_TOUCH ? 0 : ui_metrics.margin);

    write_scores(scores, sizeof(scores), &state.darts_names,
                 state.darts.rules.players, darts_left);
    rb->snprintf(start, sizeof(start), "%d", state.darts.rules.start);
    rb->snprintf(leg, sizeof(leg), "%d", state.darts.table.leg + 1);
    ui_format(detail, sizeof(detail), ui_tr(TABLETOP_START_LEG), start, leg);
    draw_choice(rect_row(area, 0, 2, ui_metrics.gap), ui_tr(TABLETOP_DARTS),
                state.darts_is_on ? detail : ui_tr(TABLETOP_DARTS_STARTS),
                state.darts_is_on ? scores : NULL, ID_DARTS);

    write_scores(scores, sizeof(scores), &state.game_names,
                 state.game.rules.players, game_score);
    rb->snprintf(detail, sizeof(detail), ui_tr(TABLETOP_ROUND),
                 state.game.table.round);
    draw_choice(rect_row(area, 1, 2, ui_metrics.gap),
                ui_tr(TABLETOP_ANY_GAME),
                state.game_is_on ? detail
                : ui_tr(UI_SMALL ? TABLETOP_GAME_PLAYERS_SHORT
                                 : TABLETOP_GAME_PLAYERS),
                state.game_is_on ? scores : NULL, ID_GAME);
}

/* ---- events ---- */

/* The app opens where it was left */
static void enter(void)
{
    static bool was_here;
    enum last_screen last = state.last_screen;

    state.last_screen = LAST_HOME;
    if (was_here)
        return;
    was_here = true;
    if (last == LAST_DARTS && state.darts_is_on)
        darts_play_open();
    else if (last == LAST_GAME && state.game_is_on)
        game_play_open();
}

static bool event(const struct ui_event *event)
{
    bool opens = event->type == UI_ACTIVATE || ui_is_onward_press(event);
    int target = event->type == UI_ACTIVATE ? event->target : ui_focus();

    if (event->type == UI_KEY_MENU)
        score_menu(ui_tr(TABLETOP_SCOREBOARD), NULL, 0);
    else if (opens && target == ID_DARTS)
        darts_open();
    else if (opens && target == ID_GAME)
        game_open();
    else
        return false;
    return true;
}

const struct ui_screen home_screen = {
    .name = "home", .enter = enter, .draw = draw, .event = event,
};
