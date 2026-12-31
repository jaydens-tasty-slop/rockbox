/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "alarms.h"
#include "calendar.h"
#include "sound.h"
#include "lib/ui/ui.h"

/* An alarm rings up to so many seconds late. Later it is one that was
 * missed, unless the clock was set to past it. */
#define LATEST_RING (15 * 60)

#define DEFAULT_SNOOZE 10

/* ---- when alarms ring ---- */

/* A second of the day, on a weekday that is 0 for Monday */
struct moment { int second, weekday; };

static struct moment moment_from_now(int32_t seconds)
{
    const struct tm *now = time_now();
    int second = second_of_day(now) + seconds;
    int days = second / SECONDS_PER_DAY - (second % SECONDS_PER_DAY < 0);

    return (struct moment){
        .second = second - days * SECONDS_PER_DAY,
        .weekday = ((now->tm_wday + 6 + days) % 7 + 7) % 7,
    };
}

static bool is_on(const struct alarm *alarm)
{
    return alarm->used && alarm->on;
}

static bool rings_on(const struct alarm *alarm, int weekday)
{
    return !alarm->days || (alarm->days & (1 << weekday));
}

static int alarm_second(const struct alarm *alarm)
{
    return (alarm->hour * 60 + alarm->minute) * 60;
}

/* -1: never */
static int32_t seconds_until(const struct alarm *alarm)
{
    int32_t snooze_left = alarm->snooze_until - seconds_now();
    struct moment now = moment_from_now(0);

    if (!is_on(alarm))
        return -1;
    if (alarm->snooze_until && snooze_left > 0)
        return snooze_left;
    for (int day = 0; day <= 7; day++) {
        int32_t seconds = day * SECONDS_PER_DAY + alarm_second(alarm) -
                          now.second;
        if (seconds > 0 && rings_on(alarm, (now.weekday + day) % 7))
            return seconds;
    }
    return -1;
}

/* Since it last should have rung. -1: never */
static int32_t seconds_since(const struct alarm *alarm, struct moment now)
{
    if (!is_on(alarm))
        return -1;
    for (int day = 0; day <= 7; day++) {
        int32_t seconds = day * SECONDS_PER_DAY + now.second -
                          alarm_second(alarm);
        if (seconds >= 0 && rings_on(alarm, (now.weekday + 7 - day) % 7))
            return seconds;
    }
    return -1;
}

int alarm_next(int32_t *seconds)
{
    int next = -1;
    int32_t soonest = 0;

    if (!time_is_set())
        return -1;
    for (int i = 0; i < MAX_ALARMS; i++) {
        int32_t until = seconds_until(&state.alarms[i]);
        if (until >= 0 && (next < 0 || until < soonest)) {
            next = i;
            soonest = until;
        }
    }
    if (seconds)
        *seconds = soonest;
    return next;
}

bool alarm_is_armed(void)
{
    return alarm_next(NULL) >= 0;
}

void alarm_ring_time(int index, int *hour, int *minute)
{
    const struct alarm *alarm = &state.alarms[index];
    int32_t snooze_left = alarm->snooze_until - seconds_now();

    *hour = alarm->hour;
    *minute = alarm->minute;
    if (time_is_set() && alarm->snooze_until && snooze_left > 0) {
        struct moment end = moment_from_now(snooze_left);
        *hour = end.second / 3600;
        *minute = end.second / 60 % 60;
    }
}

int alarm_once_weekday(const struct alarm *alarm)
{
    const struct tm *now = time_now();
    bool is_tomorrow = alarm->hour * 60 + alarm->minute <=
                       now->tm_hour * 60 + now->tm_min;

    return (now->tm_wday + (is_tomorrow ? 1 : 0)) % 7;
}

/* ---- ringing ---- */

static int32_t last_look;       /* seconds_now() then; 0: none yet */
static long last_look_tick;
static uint8_t due;             /* a bit for each alarm still to ring */

/* It should have rung, and nobody heard it. It counts as stopped. */
static void miss(int index)
{
    struct alarm *alarm = &state.alarms[index];

    alarm->missed = 1;
    alarm->snooze_until = 0;
    if (!alarm->days)
        alarm->on = 0;
    ui_log("alarm missed %d", index);
}

/* The alarms, a bit for each, whose time was in these last seconds */
static uint8_t alarms_in_last(int32_t seconds, struct moment now)
{
    uint8_t found = 0;

    for (int i = 0; i < MAX_ALARMS; i++) {
        int32_t since = seconds_since(&state.alarms[i], now);
        if (since >= 0 && since < seconds)
            found |= 1 << i;
    }
    return found;
}

static void miss_all(uint8_t alarms)
{
    for (int i = 0; i < MAX_ALARMS; i++)
        if (alarms & (1 << i))
            miss(i);
}

/* What should have rung while Clock was closed */
static void find_missed(int32_t now, struct moment moment)
{
    for (int i = 0; i < MAX_ALARMS; i++) {
        const struct alarm *alarm = &state.alarms[i];

        if (alarm->snooze_until && alarm->snooze_until < now)
            miss(i);
    }
    if (state.last_seen)
        miss_all(alarms_in_last(now - state.last_seen, moment));
}

static void find_snoozed(int32_t now)
{
    for (int i = 0; i < MAX_ALARMS; i++) {
        const struct alarm *alarm = &state.alarms[i];

        if (is_on(alarm) && alarm->snooze_until &&
            alarm->snooze_until <= now)
            due |= 1 << i;
    }
}

/* One of those due. The others ring when this is called again. */
static int take_due(void)
{
    for (int i = 0; i < MAX_ALARMS; i++) {
        struct alarm *alarm = &state.alarms[i];

        if (!(due & (1 << i)))
            continue;
        due &= ~(1 << i);
        if (!is_on(alarm))
            continue;
        alarm->snooze_until = 0;
        alarm->missed = 0;
        ui_log("alarm fire %d %02d:%02d", i, alarm->hour, alarm->minute);
        return i;
    }
    return -1;
}

/* By how many seconds the clock was set forward since the last look */
static int32_t clock_change(int32_t now)
{
    return now - last_look -
           (int32_t)(*rb->current_tick - last_look_tick) / HZ;
}

/* A snooze still takes as long as it was to */
static void move_snoozes(int32_t seconds)
{
    for (int i = 0; i < MAX_ALARMS; i++)
        if (state.alarms[i].snooze_until)
            state.alarms[i].snooze_until += seconds;
}

void alarm_look(void)
{
    struct moment moment;
    int32_t now, passed;

    do {                        /* both of the same second */
        moment = moment_from_now(0);
        now = seconds_now();
    } while (moment.second != moment_from_now(0).second);

    if (!now)
        return;
    passed = now - last_look;
    if (!last_look) {
        find_missed(now, moment);
    } else {
        bool was_set = abs((int)clock_change(now)) > 1;

        if (was_set)
            move_snoozes(clock_change(now));
        if (passed <= LATEST_RING)
            due |= alarms_in_last(passed, moment);
        else if (!was_set)
            miss_all(alarms_in_last(passed, moment));
    }
    last_look = now;
    last_look_tick = *rb->current_tick;
    find_snoozed(now);
}

bool alarm_is_due(void)
{
    return due;
}

int alarm_poll(void)
{
    alarm_look();
    return take_due();
}

void alarm_miss(int index)
{
    miss(index);
    sound_stop(SOUND_ALARM);
}

void alarm_miss_due(void)
{
    miss_all(due);
    due = 0;
}

bool alarm_any_missed(void)
{
    for (int i = 0; i < MAX_ALARMS; i++)
        if (state.alarms[i].missed)
            return true;
    return false;
}

void alarm_forget_missed(void)
{
    for (int i = 0; i < MAX_ALARMS; i++)
        state.alarms[i].missed = 0;
}

void alarm_snooze(int index)
{
    struct alarm *alarm = &state.alarms[index];

    alarm->snooze_until = seconds_now() + alarm->snooze_minutes * 60;
    ui_log("alarm snooze %d", index);
    sound_stop(SOUND_ALARM);
}

void alarm_stop(int index)
{
    struct alarm *alarm = &state.alarms[index];

    alarm->snooze_until = 0;
    if (!alarm->days)
        alarm->on = 0;
    ui_log("alarm stop %d", index);
    sound_stop(SOUND_ALARM);
}

/* ---- adding and deleting ---- */

static int free_alarm(void)
{
    for (int i = 0; i < MAX_ALARMS; i++)
        if (!state.alarms[i].used)
            return i;
    return -1;
}

bool alarm_has_room(void)
{
    return free_alarm() >= 0;
}

int alarm_add(void)
{
    int index = free_alarm(), minute = 7 * 60;

    if (index < 0)
        return -1;
    if (time_is_set())
        minute = (second_of_day(time_now()) / 300 + 1) * 5;
    state.alarms[index] = (struct alarm){
        .used = 1, .on = 1,
        .hour = minute / 60 % 24, .minute = minute % 60,
        .snooze_minutes = DEFAULT_SNOOZE,
#ifdef HAVE_SHARED_CODEC_PLUGIN_BUFFER
        .sound = ALARM_BEEP,    /* music would have to leave Clock */
#else
        .sound = ALARM_MUSIC,
#endif
    };
    return index;
}

void alarm_delete(int index)
{
    memset(&state.alarms[index], 0, sizeof(state.alarms[index]));
}

void alarm_delete_all(void)
{
    memset(state.alarms, 0, sizeof(state.alarms));
}
