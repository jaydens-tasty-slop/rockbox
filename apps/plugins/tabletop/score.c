/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Scoreboard: darts, and points for any other game. This file is what the
 * screens share. */
#include "score.h"
#include "safe_file.h"
#include "plugintexts/tabletop_english.h"

int score_menu(const char *title, const char *const *entries, int count)
{
    const struct ui_app_menu menu = {
        .title = title, .entries = entries, .count = count,
        .help = ui_tr(TABLETOP_SCORE_HELP),
        .about = ui_tr(TABLETOP_SCORE_ABOUT),
    };

    return ui_app_menu(&menu);
}

/* ---- drawing that more than one screen does ---- */

void settings_draw(struct rect area, const struct setting *settings,
                   int count, int first_id)
{
    int height = ui_metrics.row;

    if (UI_TIGHT_TOUCH)
        height = MIN(height, area.h / count);
    for (int i = 0; i < count; i++) {
        struct rect row = rect_cut_top(&area, height);
        char value[40];

        settings[i].read(value, sizeof(value));
        ui_target(row, first_id + i);
        ui_row_background(row, first_id + i);
        ui_list_row(rect_inset(row, ui_metrics.gap, 0), UI_ICON_NONE,
                    ui_tr(settings[i].name), value);
    }
}

const char *player_name(char shown[NAME_SIZE], const struct names *names,
                        int player)
{
    name_default(shown, player);
    if (rb->strcmp(shown, names->of[player]))
        return names->of[player];
    rb->snprintf(shown, NAME_SIZE, ui_tr(TABLETOP_PLAYER), player + 1);
    return shown;
}

void write_average(char text[8], int tenths)
{
    rb->snprintf(text, 8, "%d.%d", tenths / 10, tenths % 10);
    ui_number_signs(text);
}

/* The stars, cut off the right of the name's line */
static void draw_stars(struct rect *line, int stars)
{
    int size = ui_metrics.icon * 3 / 4;
    char number[4];

    if (!stars)
        return;
    ui_icon(rect_cut_right(line, size), UI_ICON_STAR, ui_colors.accent);
    rb->snprintf(number, sizeof(number), "%d", stars);
    ui_text(rect_cut_right(line, ui_text_width(number) + 2), number,
            ui_colors.accent, UI_LEFT);
}

void score_card_draw(struct rect r, const struct score_card *card, int id)
{
    ui_color color = card->is_active ? ui_colors.text : ui_colors.text_dim;
    struct rect name;
    char digits[12];

    ui_target(r, id);
    ui_fill_round(r, ui_metrics.radius, card->is_active
                  ? ui_colors.surface_high : ui_colors.surface);
    if (card->is_active) {
        struct rect side = r;           /* where the name begins */
        ui_fill(rect_inset(rect_cut_left(&side, UI_SMALL ? 2 : 3), 0,
                           ui_metrics.radius),
                ui_colors.accent);
    }
    r = rect_inset(r, ui_metrics.gap, UI_SMALL ? 1 : ui_metrics.gap / 2);
    name = rect_cut_top(&r, ui_metrics.text);
    draw_stars(&name, card->stars);
    ui_text(name, card->name,
            card->is_active ? ui_colors.accent : ui_colors.text_dim,
            UI_LEFT);
    if (r.h >= ui_metrics.text * 5 / 2)
        ui_text(rect_cut_bottom(&r, ui_metrics.text), card->detail,
                ui_colors.text_dim, UI_LEFT);
    r = rect_inset(r, 0, 2);
    rb->snprintf(digits, sizeof(digits), "%d", card->score);
    ui_digits(rect_centered(r, r.w, MIN(ui_digits_fit(r.w, r.h, digits),
                                        ui_digits_fit(r.w, r.h, "000"))),
              digits, color, UI_LEFT);
}

/* ---- */

static void leave(enum plugin_status status)
{
    bool may_speak = status != PLUGIN_USB_CONNECTED &&
                     status != PLUGIN_POWEROFF;

    if (!state_save() && may_speak && !safe_file_is_unread())
        rb->splash(3 * HZ, ui_tr(TABLETOP_NOT_SAVED));
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app scoreboard = {
        .name = "score", .first = &home_screen, .leave = leave,
        .poll = state_poll, .poll_hz = 1, .texts = &tabletop_texts,
    };

    (void)parameter;
    state_load();
    ui_texts_load(scoreboard.texts);
    if (safe_file_is_unread())
        rb->splash(3 * HZ, ui_tr(TABLETOP_GAMES_UNREAD));
    return ui_run(&scoreboard);
}
