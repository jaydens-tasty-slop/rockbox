/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Who plays, in the order of their turns. */
#include "score.h"
#include "lang.h"

enum { ID_ROWS = 1 };

static struct {
    struct names *names;
    uint8_t *count;
    bool is_playing;
} edited;

/* ---- drawing ---- */

/* The last row adds a player */
static void draw_row(struct rect r, int index, bool focused)
{
    char number[4];

    (void)focused;
    if (index == *edited.count) {
        ui_list_row(r, UI_ICON_PLUS, ui_tr(TABLETOP_ADD_PLAYER), NULL);
        return;
    }
    rb->snprintf(number, sizeof(number), "%d", index + 1);
    ui_text(rect_cut_left(&r, ui_metrics.icon), number, ui_colors.text_dim,
            UI_CENTER);
    rect_cut_left(&r, ui_metrics.gap);
    char name[NAME_SIZE];
    ui_list_row(r, UI_ICON_NONE, player_name(name, edited.names, index),
                NULL);
}

static struct ui_list list = { .draw_row = draw_row, .first_id = ID_ROWS };

static bool can_add(void)
{
    return !edited.is_playing && *edited.count < MAX_PLAYERS;
}

static void draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(TABLETOP_PLAYERS), true);
    list.count = *edited.count + can_add();
    ui_list(area, &list);
}

/* ---- changes ---- */

static bool is_blank(const char *text)
{
    while (*text == ' ')
        text++;
    return !*text;
}

/* An empty name gives the usual one */
static void rename_player(int player)
{
    char name[NAME_SIZE], usual[NAME_SIZE];

    /* nobody wants to go on from "Player 3" */
    name_default(usual, player);
    rb->strcpy(name, edited.names->of[player]);
    if (!rb->strcmp(name, usual))
        name[0] = '\0';
    state_save();           /* the keyboard gives USB the card unasked */
    if (!ui_edit_text(name, sizeof(name)))
        return;
    if (is_blank(name))
        name_default(name, player);
    rb->strcpy(edited.names->of[player], name);
}

static void swap(int player, int other)
{
    char name[NAME_SIZE];

    rb->strcpy(name, edited.names->of[player]);
    rb->strcpy(edited.names->of[player], edited.names->of[other]);
    rb->strcpy(edited.names->of[other], name);
}

static void move_up(int player)
{
    if (player > 0)
        swap(player, player - 1);
}

static void remove_player(int player)
{
    if (*edited.count == 1) {
        ui_toast(ui_tr(TABLETOP_ONE_PLAYER_AT_LEAST));
        return;
    }
    for (int i = player; i < *edited.count - 1; i++)
        swap(i, i + 1);
    name_default(edited.names->of[*edited.count - 1], *edited.count - 1);
    --*edited.count;
}

static void choose_change(int player)
{
    const char *const names[] = {
        ui_tr(TABLETOP_OTHER_NAME), ui_tr(TABLETOP_MOVE_UP),
        ui_tr(LANG_REMOVE),
    };
    char name[NAME_SIZE];
    static void (*const changes[])(int player) = {
        rename_player, move_up, remove_player,
    };
    int chosen = ui_choose(player_name(name, edited.names, player), names,
                           ARRAYLEN(names), -1);

    if (chosen >= 0)
        changes[chosen](player);
}

static bool event(const struct ui_event *event)
{
    int row = event->target - ID_ROWS;

    if (ui_list_event(&list, event))
        return true;
    if (event->type == UI_KEY_MENU) {
        score_menu(ui_tr(TABLETOP_PLAYERS), NULL, 0);
        return true;
    }
    if (event->type != UI_ACTIVATE)
        return false;
    if (row == *edited.count)
        ++*edited.count;
    else if (edited.is_playing)
        rename_player(row);
    else
        choose_change(row);
    state_changed();
    return true;
}

void names_open(struct names *names, uint8_t *count, bool is_playing)
{
    static const struct ui_screen names_screen = {
        .name = "names", .draw = draw, .event = event,
    };

    edited.names = names;
    edited.count = count;
    edited.is_playing = is_playing;
    ui_push(&names_screen);
}
