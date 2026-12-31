/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "score_state.h"
#include "safe_file.h"

#define STATE_FILE    "scoreboard.dat"
#define STATE_VERSION 1

/* After the last dart or point */
#define SAVE_AFTER (15 * HZ)

struct score_state state;
const int quick_amounts[QUICK_AMOUNTS] = { 1, 2, 5, 10 };

static bool is_changed;
static long changed_at;

void name_default(char name[NAME_SIZE], int player)
{
    rb->snprintf(name, NAME_SIZE, "Player %d", player + 1);
}

static void set_defaults(void)
{
    memset(&state, 0, sizeof(state));
    for (int i = 0; i < MAX_PLAYERS; i++) {
        name_default(state.darts_names.of[i], i);
        name_default(state.game_names.of[i], i);
    }
    darts_start(&state.darts, (struct darts_rules){
        .start = 501, .players = 2, .legs_to_win = 1 });
    game_start(&state.game, (struct game_rules){ .players = 2 });
}

static void end_strings(struct names *names)
{
    for (int i = 0; i < MAX_PLAYERS; i++)
        names->of[i][NAME_SIZE - 1] = '\0';
}

static bool is_usable(void)
{
    return state.last_screen <= LAST_GAME &&
           state.quick_amount < QUICK_AMOUNTS &&
           darts_restore(&state.darts) && game_restore(&state.game);
}

void state_load(void)
{
    if (!safe_file_read(STATE_FILE, STATE_VERSION, &state, sizeof(state)) ||
        !is_usable())
        set_defaults();
    end_strings(&state.darts_names);
    end_strings(&state.game_names);
}

bool state_save(void)
{
    bool is_saved = safe_file_write(STATE_FILE, STATE_VERSION, &state,
                                    sizeof(state));

    is_changed = is_changed && !is_saved;
    return is_saved;
}

void state_changed(void)
{
    is_changed = true;
    changed_at = *rb->current_tick;
}

void state_poll(void)
{
    if (!is_changed || TIME_BEFORE(*rb->current_tick, changed_at + SAVE_AFTER))
        return;
    changed_at = *rb->current_tick;     /* if it fails, not at once again */
    state_save();
}
