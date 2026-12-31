/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The menu of solitaire, its options and its records. */
#include "solitaire.h"
#include "card_art.h"
#include "card_options.h"
#include "card_records.h"

/* ---- options ---- */

static const ui_text_id draw_choices[] = { CARDS_ONE_CARD, CARDS_THREE_CARDS };

enum { OPTION_DRAW, OPTION_WINNABLE, OPTION_AUTOMATIC, OPTION_STATUS,
       OPTION_COLORS };

static const struct card_option options[] = {
    [OPTION_DRAW] = { CARDS_TO_DRAW, draw_choices, NULL, 2,
                      &solitaire.settings.draw_three },
    [OPTION_WINNABLE] = { CARDS_WINNABLE, NULL, NULL, 0,
                          &solitaire.settings.winnable_only },
    [OPTION_AUTOMATIC] = { CARDS_AUTOMATIC, NULL, NULL, 0,
                           &solitaire.settings.automatic },
    [OPTION_STATUS] = { CARDS_SHOW_STATUS, NULL, NULL, 0,
                        &solitaire.settings.show_status },
    [OPTION_COLORS] = { CARDS_FOUR_COLOURS, NULL, NULL, 0,
                        &solitaire.settings.four_colors },
};

static void option_changed(int index)
{
    if (index != OPTION_DRAW)
        return;
    /* a game that has begun keeps its rules */
    if (solitaire.in_play)
        ui_toast(ui_tr(CARDS_NEXT_DEAL));
    else
        solitaire_start_deal(solitaire.game.deal);
}

static const struct card_options solitaire_options_list = {
    .options = options, .count = ARRAYLEN(options), .changed = option_changed,
};

/* ---- records ---- */

enum { ID_KIND = 1 };                   /* drawing one, drawing three */

static int kind;

#define RECORDS 6

static void collect_records(struct card_record list[RECORDS])
{
    const struct solitaire_record *record = &solitaire.records[kind];

    card_record_number(&list[0], ui_tr(CARDS_PLAYED), record->played);
    card_record_percent(&list[1], ui_tr(CARDS_WON_SHARE), record->won,
                        record->played);
    card_record_number(&list[2], ui_tr(CARDS_STREAK), record->streak);
    card_record_number(&list[3], ui_tr(CARDS_LONGEST), record->best_streak);
    card_record_best(&list[4], ui_tr(CARDS_BEST_TIME), record->best_seconds);
    card_record_best(&list[5], ui_tr(CARDS_BEST_MOVES), record->fewest_moves);
    if (record->best_seconds)
        ui_format_seconds(list[4].value, sizeof(list[4].value),
                          record->best_seconds);
}

static void records_draw(void)
{
    struct card_record list[RECORDS];
    struct rect area = ui_screen_area();
    int label_width = area.w / 2 - 2 * ui_metrics.gap;
    const char *const tabs[] = {
        ui_line_that_fits(label_width, ui_tr(CARDS_DRAW_1),
                          ui_tr(CARDS_DRAW_1_SHORT)),
        ui_line_that_fits(label_width, ui_tr(CARDS_DRAW_3),
                          ui_tr(CARDS_DRAW_3_SHORT)),
    };

    ui_header(&area, ui_tr(CARDS_RECORDS), false);
    ui_segments(rect_cut_top(&area, ui_metrics.button), tabs,
                ARRAYLEN(tabs), kind, ID_KIND);
    rect_cut_top(&area, ui_metrics.gap);
    rect_cut_bottom(&area, ui_metrics.gap);
    collect_records(list);
    card_records_draw(area, list, RECORDS, 1);
}

static bool records_event(const struct ui_event *event)
{
    if (event->type != UI_ACTIVATE)
        return card_records_event(event);
    kind = event->target - ID_KIND;
    return true;
}

static void records_enter(void)
{
    kind = solitaire.game.draw_count == 3;
    ui_set_focus(ID_KIND + kind);
}

static const struct ui_screen records_screen = {
    .name = "records", .enter = records_enter, .draw = records_draw,
    .event = records_event,
};

void solitaire_open_records(void)
{
    ui_push(&records_screen);
}

/* ---- the menu ---- */

static bool may_give_up(void)
{
    return !solitaire.in_play || ui_confirm(ui_tr(CARDS_GIVE_UP));
}

static void deal_out(uint32_t deal)
{
    if (!may_give_up())
        return;
    if (deal)
        solitaire_start_deal(deal);
    else
        solitaire_start_new_deal();
    solitaire_table_deal();
}

void solitaire_open_menu(void)
{
    enum { MENU_NEW, MENU_SAME, MENU_RECORDS, MENU_OPTIONS };
    const char *const entries[] = {
        [MENU_NEW] = ui_tr(CARDS_NEW_DEAL),
        [MENU_SAME] = ui_tr(CARDS_SAME_DEAL),
        [MENU_RECORDS] = ui_tr(CARDS_RECORDS),
        [MENU_OPTIONS] = ui_tr(CARDS_OPTIONS),
    };
    static char title[40];
    struct ui_app_menu menu = {
        .title = title, .entries = entries, .count = ARRAYLEN(entries),
        .help = ui_tr(CARDS_SOLITAIRE_HELP),
    };

    rb->snprintf(title, sizeof(title), ui_tr(CARDS_DEAL_NUMBER),
                 (unsigned long)solitaire.game.deal);
    int chosen = ui_app_menu(&menu);
    card_art_mix_colors();              /* the appearance may be another */
    switch (chosen) {
    case MENU_NEW:
        deal_out(0);
        break;
    case MENU_SAME:
        deal_out(solitaire.game.deal);
        break;
    case MENU_RECORDS:
        solitaire_open_records();
        break;
    case MENU_OPTIONS:
        card_options_open(&solitaire_options_list);
        break;
    default:
        break;
    }
}
