/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Klondike solitaire: the start, the end, and what is kept. */
#include "solitaire.h"
#include "card_save.h"
#include "solitaire_deals.h"
#include "plugintexts/cards_english.h"

#define SAVE_FILE       PLUGIN_DATA_DIR "/solitaire.dat"
#define SAVE_VERSION    1

struct solitaire_save solitaire;

static struct solitaire_record *record(void)
{
    return &solitaire.records[solitaire.game.draw_count == 3];
}

/* ---- games ---- */

void solitaire_start_deal(uint32_t deal)
{
    if (solitaire.in_play)
        record()->streak = 0;
    solitaire.in_play = false;
    solitaire.seconds = 0;
    solitaire_deal(&solitaire.game, deal,
                   solitaire.settings.draw_three ? 3 : 1);
    ui_log("deal %lu", (unsigned long)deal);
}

void solitaire_start_new_deal(void)
{
    /* when the player was used is chance enough */
    solitaire.random ^= *rb->current_tick;
    solitaire_start_deal(solitaire_pick_deal(
        &solitaire.random, solitaire.settings.winnable_only));
}

void solitaire_count_first_move(void)
{
    if (solitaire.in_play)
        return;
    solitaire.in_play = true;
    record()->played++;
}

void solitaire_count_win(void)
{
    struct solitaire_record *best = record();
    uint32_t moves = solitaire.game.moves;

    solitaire.in_play = false;
    best->won++;
    best->streak++;
    best->best_streak = MAX(best->best_streak, best->streak);
    if (best->best_seconds == 0 || solitaire.seconds < best->best_seconds)
        best->best_seconds = MAX(solitaire.seconds, 1);
    if (best->fewest_moves == 0 || moves < best->fewest_moves)
        best->fewest_moves = moves;
    ui_log("won in %lu s", (unsigned long)solitaire.seconds);
}

/* ---- the file ---- */

static void load(void)
{
    if (!card_save_read(SAVE_FILE, SAVE_VERSION, &solitaire,
                        sizeof(solitaire))) {
        memset(&solitaire, 0, sizeof(solitaire));
        solitaire.settings = (struct solitaire_settings){
            .winnable_only = true, .automatic = true, .show_status = true,
        };
    }
    if (!solitaire_is_valid(&solitaire.game) ||
        solitaire_is_won(&solitaire.game)) {
        solitaire.in_play = false;
        solitaire_start_new_deal();
    }
}

static void save(enum plugin_status status)
{
    bool may_speak = status != PLUGIN_USB_CONNECTED &&
                     status != PLUGIN_POWEROFF;

    if (!card_save_write(SAVE_VERSION) && may_speak && !card_save_is_unread())
        rb->splash(3 * HZ, ui_tr(CARDS_NOT_SAVED));
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app app = {
        .name = "solitaire", .first = &solitaire_table_screen, .leave = save,
        .texts = &cards_texts,
    };

    (void)parameter;
    load();
    ui_texts_load(app.texts);
    if (card_save_is_unread())
        rb->splash(3 * HZ, ui_tr(CARDS_UNREAD));
    return ui_run(&app);
}
