/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A number typed on keys. */
#include "score.h"

enum { ID_KEYS = 1, ID_ACTIONS = 20 };

/* The keypad, a row after the other; the digits are themselves */
enum { KEY_CLEAR = 10, KEY_DELETE };
static const uint8_t keys[] = {
    1, 2, 3, 4, 5, 6, 7, 8, 9, KEY_CLEAR, 0, KEY_DELETE,
};
#define COLUMNS 3
#define ROWS    ((int)ARRAYLEN(keys) / COLUMNS)

static struct number_question asked;
static int typed;

/* ---- drawing ---- */

static void draw_key(struct rect r, int index)
{
    int key = keys[index], id = ID_KEYS + index;
    char digit[2] = { '0' + key, '\0' };

    ui_card(r, id);
    if (key == KEY_DELETE)
        ui_name(id, "Delete");
    if (key == KEY_CLEAR)
        ui_text(r, "C", ui_colors.text_dim, UI_CENTER);
    else if (key == KEY_DELETE)
        ui_icon(rect_centered(r, ui_metrics.icon, ui_metrics.icon),
                UI_ICON_BACK, ui_colors.text_dim);
    else
        ui_digits(rect_centered(r, r.w, r.h / 2), digit, ui_colors.text,
                  UI_CENTER);
}

static void draw_actions(struct rect area)
{
    char label[40];

    for (int i = 0; i < asked.action_count; i++) {
        bool is_main = i == asked.action_count - 1;
        struct rect button = UI_TIGHT_TOUCH
            ? rect_row(area, i, asked.action_count, ui_metrics.gap / 2)
            : rect_column(area, i, asked.action_count, ui_metrics.gap);

        const struct number_action *action = &asked.actions[i];

        rb->snprintf(label, sizeof(label),
                     ui_tr(typed ? action->label_number : action->label),
                     typed);
        if (ui_text_width(label) > button.w - 3 * ui_metrics.gap)
            rb->strlcpy(label, ui_tr(action->label), sizeof(label));
        ui_button(button, label, is_main ? UI_PRIMARY : UI_SECONDARY,
                  ID_ACTIONS + i);
    }
}

/* The number so far, below what it is for, or beside it on a tight screen */
static void draw_typed(struct rect r)
{
    char digits[8], detail[64];

    rb->snprintf(detail, sizeof(detail), ui_tr(asked.detail),
                 asked.detail_value);
    ui_text(UI_TIGHT_TOUCH ? rect_cut_left(&r, r.w / 2)
                           : rect_cut_top(&r, ui_metrics.text),
            detail, ui_colors.text_dim, UI_CENTER);
    rb->snprintf(digits, sizeof(digits), "%d", typed);
    ui_say_changes(r);
    ui_digits(rect_inset(r, 0, UI_SMALL ? 2 : ui_metrics.gap / 2), digits,
              typed ? ui_colors.text : ui_colors.text_dim, UI_CENTER);
}

static void draw_keys(struct rect area)
{
    bool mirrored = ui_mirror_pause();  /* a keypad */

    for (int i = 0; i < (int)ARRAYLEN(keys); i++)
        draw_key(rect_cell(area, i % COLUMNS, COLUMNS, i / COLUMNS, ROWS,
                           ui_metrics.gap / 2), i);
    ui_mirror_resume(mirrored);
}

static const char *title(char name[NAME_SIZE])
{
    return asked.player < 0 ? ui_tr(asked.title)
                            : player_name(name, &state.game_names,
                                          asked.player);
}

#if UI_TIGHT_TOUCH
/* The number beside Back and the actions beside the keys, which need the
 * height for a finger */
static void draw(void)
{
    struct rect area = ui_screen_area(), actions;
    char name[NAME_SIZE];

    draw_typed(ui_header_room(&area, title(name)));
    actions = rect_cut_right(&area, area.w / (COLUMNS + 1));
    rect_cut_right(&area, ui_metrics.gap / 2);
    draw_actions(actions);
    draw_keys(area);
}
#else
static void draw(void)
{
    struct rect area = ui_screen_area();
    char name[NAME_SIZE];

    ui_header(&area, title(name), true);
    draw_actions(ui_cut_button_row(&area));
    draw_typed(rect_cut_top(&area, area.h * 3 / 10));
    draw_keys(area);
}
#endif

/* ---- events ---- */

static void press(int key)
{
    if (key == KEY_CLEAR)
        typed = 0;
    else if (key == KEY_DELETE)
        typed /= 10;
    else if (typed * 10 + key <= asked.most)
        typed = typed * 10 + key;
}

static bool event(const struct ui_event *event)
{
    if (event->type == UI_KEY_MENU) {
        score_menu(ui_tr(TABLETOP_SCOREBOARD), NULL, 0);
        return true;
    }
    if (event->type != UI_ACTIVATE)
        return false;
    if (event->target < ID_ACTIONS) {
        press(keys[event->target - ID_KEYS]);
        return true;
    }
    ui_pop();
    asked.actions[event->target - ID_ACTIONS].run(typed);
    return true;
}

void number_open(const struct number_question *question)
{
    static const struct ui_screen number_screen = {
        .name = "number", .draw = draw, .event = event, .grid = true,
    };

    asked = *question;
    typed = 0;
    ui_push(&number_screen);
    ui_set_focus(ID_KEYS + 4);          /* the 5, in the middle */
}
