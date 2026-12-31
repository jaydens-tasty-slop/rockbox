/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "dice_state.h"
#include "dice_random.h"
#include "safe_file.h"

#define STATE_FILE    "dice.dat"
#define STATE_VERSION 1

struct dice_state state;

static void set_defaults(void)
{
    static const struct dice_set usual_sets[] = {
        { { [DIE_6] = 1 }, 0 }, { { [DIE_6] = 2 }, 0 },
        { { [DIE_6] = 5 }, 0 }, { { [DIE_20] = 1 }, 0 },
        { { [DIE_100] = 1 }, 0 },
    };

    memset(&state, 0, sizeof(state));
    memcpy(state.saved, usual_sets, sizeof(usual_sets));
    state.saved_count = ARRAYLEN(usual_sets);
    state.roll.set = usual_sets[1];
    state.number_low = 1;
    state.number_high = 100;
    state.number_picked = -1;
}

/* The checksum was right, so only another version of this code could have
 * written nonsense: but nothing below may be used as an index unchecked */
static bool is_usable(void)
{
    bool usable = roll_is_good(&state.roll) &&
                  state.saved_count <= MAX_SAVED_SETS &&
                  state.history_count <= MAX_HISTORY &&
                  state.history_next < MAX_HISTORY &&
                  state.number_low >= 0 &&
                  state.number_low <= state.number_high &&
                  state.number_high <= LARGEST_NUMBER;

    for (int i = 0; usable && i < state.saved_count; i++)
        usable = set_is_good(&state.saved[i]);
    for (int i = 0; usable && i < state.history_count; i++)
        usable = roll_is_good(history_get(i));
    return usable;
}

/* A player without a clock starts at the same tick with the same rand():
 * the seed in the file makes the difference there */
static void seed_random(void)
{
    const struct tm *now = rb->get_time();

    random_stir(state.seed);
    random_stir(*rb->current_tick);
    random_stir(rb->rand());
    random_stir((now->tm_yday * 24 + now->tm_hour) * 3600 +
                now->tm_min * 60 + now->tm_sec);
}

void state_load(void)
{
    if (!safe_file_read(STATE_FILE, STATE_VERSION, &state, sizeof(state)) ||
        !is_usable())
        set_defaults();
    seed_random();
}

void state_save(void)
{
    state.seed = random_word();
    safe_file_write(STATE_FILE, STATE_VERSION, &state, sizeof(state));
}

void state_use_set(const struct dice_set *set)
{
    struct dice_set chosen = *set;      /* may be the tray's own */

    memset(&state.roll, 0, sizeof(state.roll));
    state.roll.set = chosen;
    state.held = 0;
}

/* ---- saved sets ---- */

int saved_find(const struct dice_set *set)
{
    for (int i = 0; i < state.saved_count; i++)
        if (set_equals(&state.saved[i], set))
            return i;
    return -1;
}

bool saved_add(const struct dice_set *set)
{
    if (state.saved_count == MAX_SAVED_SETS)
        return false;
    state.saved[state.saved_count++] = *set;
    return true;
}

void saved_remove(int index)
{
    state.saved_count--;
    memmove(&state.saved[index], &state.saved[index + 1],
            (state.saved_count - index) * sizeof(state.saved[0]));
}

/* ---- rolling and the history ---- */

void state_roll(void)
{
    random_stir(*rb->current_tick);     /* when the user presses */
    roll_dice(&state.roll, state.held);
    state.history[state.history_next] = state.roll;
    state.history_next = (state.history_next + 1) % MAX_HISTORY;
    state.history_count = MIN(state.history_count + 1, MAX_HISTORY);
}

const struct roll *history_get(int age)
{
    return &state.history[(state.history_next + MAX_HISTORY - 1 - age) %
                          MAX_HISTORY];
}

void history_clear(void)
{
    state.history_count = 0;
}
