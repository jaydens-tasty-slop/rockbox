/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What Clock keeps in its file: the alarms, the timers, the stopwatch, the
 * game and the settings. The files of the tools work on `state`; this one
 * loads and saves it. */
#ifndef CLOCK_STATE_H
#define CLOCK_STATE_H

#include "plugin.h"
#include "running_time.h"

#define MAX_ALARMS  8
#define MAX_TIMERS  4
#define MAX_LAPS    64
#define MAX_PLAYERS 10

/* Durations are in centiseconds */
#define CS_PER_SECOND 100
#define CS_PER_MINUTE (60 * CS_PER_SECOND)
#define CS_PER_HOUR   (60 * CS_PER_MINUTE)

enum face_mode { FACE_DIGITAL, FACE_ANALOG, FACE_BINARY, FACE_MODES };
/* The looks of each mode */
enum { LOOK_MONOLINE, LOOK_STACKED };
enum { LOOK_ROUND_DIAL, LOOK_SQUARE_DIAL };
enum { LOOK_BIT_COLUMNS, LOOK_BIT_ROWS, LOOK_BIT_ROWS_DIGITS };
enum date_format { DATE_NONE, DATE_US, DATE_EUROPEAN, DATE_JAPANESE };
enum backlight_mode { BACKLIGHT_OFF, BACKLIGHT_SYSTEM, BACKLIGHT_ON };
enum alarm_sound { ALARM_BEEP, ALARM_MUSIC };

/* The layout of these is the file's: a change needs a new STATE_VERSION and
 * a way to read the old one. */

struct face_settings {
    uint8_t mode;               /* enum face_mode */
    uint8_t look[FACE_MODES];   /* the one last used in each mode */
    uint8_t date_format;
    uint8_t show_seconds, blink_colon;
    uint8_t dial_date, dial_seconds, dial_border;
    uint8_t backlight;          /* while Clock is open */
    uint8_t idle_power_off;
};

struct alarm {
    uint8_t used, on, hour, minute;
    uint8_t days;               /* bit 0 Monday ... bit 6 Sunday; 0: once */
    uint8_t sound;
    uint8_t snooze_minutes;     /* 0: no snooze */
    uint8_t missed;             /* it last rang unheard, or not at all */
    int32_t snooze_until;       /* seconds_now() then; 0: not snoozing */
};

struct stopwatch {
    struct running_time time;
    int32_t laps;               /* goes on counting past MAX_LAPS */
    int32_t lap_ends[MAX_LAPS]; /* a ring: lap n is at (n - 1) % MAX_LAPS */
};

struct countdown {
    uint8_t used, rang;
    int32_t duration;
    struct running_time time;
};

struct game {
    uint8_t players, current, started, paused;
    int32_t total;              /* each player's time */
    int32_t move_limit;         /* 0: none */
    int32_t used[MAX_PLAYERS];
    uint16_t deleted;           /* a bit for each player */
    struct running_time move;
};

struct clock_state {
    uint32_t magic, version, size;
    struct face_settings face;
    struct alarm alarms[MAX_ALARMS];
    struct stopwatch stopwatch;
    struct countdown timers[MAX_TIMERS];
    int32_t last_duration;      /* what a new timer starts at */
    struct game game;
    int32_t last_seen;          /* seconds_now() when Clock last saved */
    int32_t save_tick, save_seconds;
    uint8_t time_lost_once;     /* this player forgets the time when off */
};

extern struct clock_state state;

/* False: the file is there but can't be read now, and changes stay unsaved */
bool state_load(void);
/* Writes the file if something changed */
void state_save(void);
void state_reset_face(void);

/* An alarm is on, or something runs that would stop if the player went off */
bool state_needs_player_on(void);

#endif
