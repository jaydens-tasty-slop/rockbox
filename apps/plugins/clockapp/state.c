/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "state.h"
#include "alarms.h"
#include "calendar.h"
#include "timers.h"
#include "lib/ui/ui_numbers.h"
#include "lib/ui/ui_saved.h"

#define STATE_FILE    PLUGIN_APPS_DATA_DIR "/clock.dat"
#define STATE_MAGIC   0x434c4b41
#define STATE_VERSION 1

#define DEFAULT_DURATION (5 * CS_PER_MINUTE)

/* The file is worth writing for its last_seen alone this often, in seconds */
#define LAST_SEEN_AGE 3600

/* A time that ran while the player was off grows by no more, in seconds: a
 * count of centiseconds has room for 248 days */
#define LONGEST_OFF (100 * SECONDS_PER_DAY)

struct clock_state state;
static struct ui_saved file = {
    .path = STATE_FILE, .parts = { { &state, sizeof(state) } },
};

/* Of what the file holds, to tell whether a write would change anything */
static uint32_t file_checksum;
static int32_t file_last_seen;

/* ---- defaults ---- */

/* The order the user's language says a date in, as the old clock had it */
static enum date_format language_date_format(void)
{
    for (const char *c = rb->str(LANG_VOICED_DATE_FORMAT); *c; c++) {
        if (*c == 'd')
            return DATE_EUROPEAN;
        if (*c == 'Y')
            return DATE_JAPANESE;
        if (*c == 'A' || *c == 'm')
            return DATE_US;
    }
    return DATE_EUROPEAN;
}

void state_reset_face(void)
{
    state.face = (struct face_settings){
        .mode = FACE_DIGITAL,
        .date_format = language_date_format(),
        .show_seconds = 1, .dial_seconds = 1, .dial_border = 1,
        .backlight = BACKLIGHT_SYSTEM,
        .idle_power_off = 1,
    };
}

static void reset_game(void)
{
    state.game = (struct game){ .players = 2, .total = DEFAULT_DURATION };
}

static void set_defaults(void)
{
    memset(&state, 0, sizeof(state));
    state.magic = STATE_MAGIC;
    state.version = STATE_VERSION;
    state.size = sizeof(state);
    state_reset_face();
    state.last_duration = DEFAULT_DURATION;
    reset_game();
}

/* ---- what the file holds ---- */

/* Without the fields that say when it was saved, which come last */
static uint32_t checksum(void)
{
    return rb->crc_32(&state, offsetof(struct clock_state, last_seen),
                      0xffffffff);
}

static void note_file_matches(void)
{
    file_checksum = checksum();
    file_last_seen = state.last_seen;
}

/* ---- loading ---- */

static bool is_our_file(void)
{
    return state.magic == STATE_MAGIC && state.version == STATE_VERSION &&
           state.size == sizeof(state);
}

static bool face_is_usable(const struct face_settings *face)
{
    static const uint8_t looks[FACE_MODES] = { 2, 2, 3 };

    for (int i = 0; i < FACE_MODES; i++)
        if (face->look[i] >= looks[i])
            return false;
    return face->mode < FACE_MODES;
}

static bool game_is_usable(const struct game *game)
{
    return game->players >= 1 && game->players <= MAX_PLAYERS &&
           game->current < game->players &&
           game->deleted + 1 < 1 << game->players;      /* not all */
}

/* What is used as an index or a divisor must be good whatever the file holds.
 * What isn't begins anew, and the rest stays. */
static void repair(void)
{
    if (!face_is_usable(&state.face))
        state_reset_face();
    for (int i = 0; i < MAX_ALARMS; i++)
        if (state.alarms[i].hour >= 24 || state.alarms[i].minute >= 60)
            memset(&state.alarms[i], 0, sizeof(state.alarms[i]));
    if (state.stopwatch.laps < 0)
        memset(&state.stopwatch, 0, sizeof(state.stopwatch));
    if (!game_is_usable(&state.game))
        reset_game();
}

/* The player hasn't been off since the file was written: the ticks and the
 * clock have moved on by the same */
static bool is_same_session(void)
{
    long ticks = *rb->current_tick - state.save_tick;
    int32_t now = seconds_now();

    if (ticks < 0)
        return false;
    if (!now || !state.save_seconds)
        return true;
    return abs((int)(ticks / HZ - (now - state.save_seconds))) <= 2;
}

/* -1: there is no clock to tell. One that was set back, or that is wrong by
 * months, must not make a time negative. */
static int32_t seconds_since_save(void)
{
    int32_t now = seconds_now();

    if (!now || !state.save_seconds)
        return -1;
    return ui_clamp(now - state.save_seconds, 0, LONGEST_OFF);
}

static void resume_running_times(void)
{
    int32_t since = seconds_since_save();

    running_time_resume(&state.stopwatch.time, state.save_tick, since);
    running_time_resume(&state.game.move, state.save_tick, since);
    for (int i = 0; i < MAX_TIMERS; i++)
        running_time_resume(&state.timers[i].time, state.save_tick, since);
}

bool state_load(void)
{
    if (!ui_saved_load(&file) || !is_our_file())
        set_defaults();
    else {
        repair();
        if (!is_same_session())
            resume_running_times();
        timers_forget_missed();
    }
    if (!time_is_set() && state.last_seen)
        state.time_lost_once = 1;
    note_file_matches();
    return !file.is_unread;
}

/* ---- saving ---- */

static bool is_running(void)
{
    return state.stopwatch.time.running || state.game.move.running ||
           timers_are_running();
}

void state_save(void)
{
    int32_t now = seconds_now();
    int32_t unseen_for = now - file_last_seen;
    bool last_seen_is_old = now && (unseen_for < 0 ||
                                    unseen_for > LAST_SEEN_AGE);

    if (!last_seen_is_old && checksum() == file_checksum && !is_running() &&
        !alarm_is_armed())              /* it is missed from last_seen on */
        return;
    state.save_tick = *rb->current_tick;
    state.save_seconds = now;
    if (now)
        state.last_seen = now;

    if (ui_saved_store(&file) == UI_FILE_SAVED)
        note_file_matches();
}

bool state_needs_player_on(void)
{
    return !state.face.idle_power_off || alarm_is_armed() || is_running();
}

_Static_assert(sizeof(struct clock_state) == 584,
               "a file of another size: count STATE_VERSION up");
