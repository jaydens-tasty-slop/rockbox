/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Lists to read: how everybody does at darts, and every step of the other
 * game. */
#include "score.h"

static bool list_event(struct ui_list *list, const char *title,
                       const struct ui_event *event)
{
    if (ui_list_event(list, event))
        return true;
    if (event->type != UI_KEY_MENU)
        return false;
    score_menu(title, NULL, 0);
    return true;
}

/* ---- darts ---- */

static void draw_darts_row(struct rect r, int index, bool focused)
{
    const struct darts_player *player = &state.darts.table.players[index];
    struct rect first = rect_cut_top(&r, r.h / 2);
    char left[8], text[96], name[NAME_SIZE];
    char average[8], best[8], legs[8];

    (void)focused;
    rb->snprintf(left, sizeof(left), "%d", player->left);
    ui_list_row(first, UI_ICON_NONE,
                player_name(name, &state.darts_names, index), left);
    write_average(average, darts_average(player));
    rb->snprintf(best, sizeof(best), "%d", player->best_visit);
    rb->snprintf(legs, sizeof(legs), "%d", player->legs);
    ui_format(text, sizeof(text), ui_tr(TABLETOP_PLAYER_STATS), average, best,
              legs);
    ui_text(r, text, ui_colors.text_dim, UI_LEFT);
}

static struct ui_list darts_list = { .draw_row = draw_darts_row };

static void draw_darts(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(TABLETOP_TABLE), true);
    darts_list.count = state.darts.rules.players;
    darts_list.row_height = 2 * ui_metrics.text + ui_metrics.gap;
    ui_list(area, &darts_list);
}

static bool darts_event(const struct ui_event *event)
{
    return list_event(&darts_list, ui_tr(TABLETOP_DARTS), event);
}

void darts_table_open(void)
{
    static const struct ui_screen darts_table_screen = {
        .name = "table", .draw = draw_darts, .event = darts_event,
    };

    ui_push(&darts_table_screen);
}

/* ---- the steps of the other game, the newest first ---- */

static void draw_step_row(struct rect r, int index, bool focused)
{
    int step_index = state.game.step_count - 1 - index;
    struct step step = state.game.steps[step_index];
    struct game_table table = game_table_at(&state.game, step_index);
    char text[NAME_SIZE + 8], score[12];

    (void)focused;
    if (step.player == NEXT_ROUND) {
        rb->snprintf(text, sizeof(text), ui_tr(TABLETOP_ROUND), table.round);
        ui_text(r, text, ui_colors.accent, UI_LEFT);
        return;
    }
    char name[NAME_SIZE];
    rb->snprintf(text, sizeof(text), "%+d %s", step.amount,
                 player_name(name, &state.game_names, step.player));
    rb->snprintf(score, sizeof(score), "%ld",
                 (long)table.scores[step.player]);
    ui_list_row(r, UI_ICON_NONE, text, score);
}

static struct ui_list steps_list = { .draw_row = draw_step_row };

static void draw_steps(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(TABLETOP_HISTORY), true);
    steps_list.count = state.game.step_count;
    steps_list.row_height = ui_metrics.text + ui_metrics.gap;
    if (steps_list.count)
        ui_list(area, &steps_list);
    else
        ui_message(area, UI_ICON_CLOCK, ui_tr(TABLETOP_NO_POINTS), NULL);
}

static bool steps_event(const struct ui_event *event)
{
    return list_event(&steps_list, ui_tr(TABLETOP_HISTORY), event);
}

void game_steps_open(void)
{
    static const struct ui_screen steps_screen = {
        .name = "steps", .draw = draw_steps, .event = steps_event,
    };

    ui_list_show(&steps_list, 0);
    ui_push(&steps_screen);
}
