/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "battery.h"
#include "format.h"
#include "powermgmt.h"
#include "lib/ui/ui_texts.h"
#include "plugintexts/playerinfo.h"
#ifdef SIMULATOR
#include "sim_values.h"
#endif

#define LOG_FILE        HOME_DIR "/battery_bench.txt"
#define LOG_MAX_BYTES   (256 * 1024)    /* some 70 hours; older is skipped */
#define LOW_PERCENT     15

/* ---- now ---- */

static enum battery_state read_state(void)
{
#if CONFIG_CHARGING >= CHARGING_MONITOR
    if (rb->charging_state())
        return BATTERY_CHARGING;
#endif
#if CONFIG_CHARGING
    if (rb->charger_inserted())
        return BATTERY_PLUGGED_IN;
#endif
    return BATTERY_IN_USE;
}

struct battery_reading battery_read(void)
{
    struct battery_reading reading = {
        .percent = rb->battery_level(),
        .millivolts = rb->battery_voltage(),
        .minutes_left = rb->battery_time(),
        .state = read_state(),
    };

#ifdef SIMULATOR
    sim_battery_reading(&reading);
#endif
    return reading;
}

bool battery_is_low(const struct battery_reading *reading)
{
    return reading->percent >= 0 && reading->percent <= LOW_PERCENT &&
           reading->state == BATTERY_IN_USE;
}

char *battery_describe(char *text, size_t size,
                       const struct battery_reading *reading)
{
    if (reading->state == BATTERY_CHARGING)
        rb->strlcpy(text, ui_tr(PLAYERINFO_CHARGING), size);
    else if (reading->state == BATTERY_PLUGGED_IN)
        rb->strlcpy(text, ui_tr(PLAYERINFO_PLUGGED_IN), size);
    else if (reading->minutes_left > 0) {
        char time[32];

        format_rough_duration(time, sizeof(time), reading->minutes_left * 60);
        rb->snprintf(text, size, ui_tr(PLAYERINFO_TIME_LEFT), time);
    } else
        rb->strlcpy(text, ui_tr(PLAYERINFO_ON_BATTERY), size);
    return text;
}

/* ---- the last two hours ---- */

void battery_history(struct chart_series *series)
{
    const unsigned short *history = rb->device_battery_tables->history;

#ifdef SIMULATOR
    history = sim_battery_history();
#endif
    chart_series_clear(series);
    /* the newest is first; 0 is a minute from before the player was on */
    int count = 0;
    while (count < POWER_HISTORY_LEN && history[count] > 0)
        count++;
    for (int i = count - 1; i >= 0; i--)
        chart_series_add(series, -i, history[i]);
}

/* ---- the test's log ---- */

static struct battery_log *test_log;
static struct chart_series *log_series;
static int log_file = -1;
static off_t log_position, log_size;
static uint32_t first_second;

bool battery_log_exists(void)
{
    return rb->file_exists(LOG_FILE);
}

static void begin_test(void)
{
    chart_series_clear(log_series);
    rb->memset(test_log, 0, sizeof(*test_log));
}

bool battery_log_start(struct battery_log *the_log,
                       struct chart_series *series)
{
    test_log = the_log;
    log_series = series;
    log_file = rb->open(LOG_FILE, O_RDONLY);
    if (log_file < 0)
        return false;
    log_size = rb->ffilesize(log_file);
    log_position = MAX(log_size - LOG_MAX_BYTES, 0);
    if (log_position > 0) {
        /* somewhere in a line: that one is no use */
        rb->lseek(log_file, log_position, SEEK_SET);
        battery_log_step();
    }
    begin_test();
    return true;
}

void battery_log_stop(void)
{
    if (log_file >= 0)
        rb->close(log_file);
    log_file = -1;
}

int battery_log_progress(void)
{
    return log_size > 0 ? (int64_t)log_position * 1000 / log_size : 1000;
}

/* The number after the next comma, and *text moved to it */
static int next_number(const char **text)
{
    const char *comma = rb->strchr(*text, ',');

    if (!comma)
        return -1;
    comma++;
    while (*comma == ' ')
        comma++;
    *text = comma;
    return rb->atoi(comma);
}

/* "00:01:00,  00060,     100%,     12:30,         4100,     -,  -" is time,
 * seconds, level, time left and voltage. Other lines are remarks. */
static void read_log_line(const char *line)
{
    int seconds, percent, millivolts;

    if (rb->strstr(line, "Battery bench run")) {
        begin_test();
        return;
    }
    if (line[0] < '0' || line[0] > '9')
        return;
    seconds = next_number(&line);
    percent = next_number(&line);
    next_number(&line);                 /* the time left: a guess */
    millivolts = next_number(&line);
    if (seconds < 0 || percent < 0 || percent > 100)
        return;

    if (log_series->count == 0) {
        first_second = seconds;
        test_log->first_percent = percent;
    } else if ((uint32_t)seconds < first_second + test_log->seconds)
        return;                         /* time doesn't go back */
    test_log->seconds = seconds - first_second;
    test_log->last_percent = percent;
    test_log->last_millivolts = millivolts;
    chart_series_add(log_series, test_log->seconds, percent);
}

bool battery_log_step(void)
{
    char line[120];
    int length = rb->read_line(log_file, line, sizeof(line));

    if (length <= 0)
        return false;
    log_position += length;
    read_log_line(line);
    return true;
}
