/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "player.h"
#include "../../lib/ui/ui_saved.h"
#include "../calendar.h"
#include "../clock.h"

/* The core's own, not the PC's */
time_t rockbox_mktime(struct tm *time);
#define mktime rockbox_mktime
#include "../../../../firmware/libc/mktime.c"
#undef mktime

long player_tick;
struct user_settings user_settings;
int beeps_played;

static struct tm now;
static int ticks_of_second;

/* ---- the clock ---- */

static int number_of_name(const char *const *names, int count,
                          const char *name)
{
    for (int i = 0; i < count; i++)
        if (strncmp(names[i], name, 3) == 0)
            return i;
    printf("no such name: %s\n", name);
    exit(1);
}

static const char *const day_names[7] = {
    "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"
};

void set_clock(const char *text)
{
    char weekday[4];

    if (sscanf(text, "%3s %d-%d-%d %d:%d:%d", weekday, &now.tm_year,
               &now.tm_mon, &now.tm_mday, &now.tm_hour, &now.tm_min,
               &now.tm_sec) != 7) {
        printf("not a time: %s\n", text);
        exit(1);
    }
    now.tm_wday = number_of_name(day_names, 7, weekday);
    now.tm_year -= 1900;
    now.tm_mon--;
    ticks_of_second = 0;
}

const char *clock_text(void)
{
    static char text[40];

    snprintf(text, sizeof(text), "%s %d-%02d-%02d %02d:%02d:%02d",
             day_names[now.tm_wday], now.tm_year + 1900, now.tm_mon + 1,
             now.tm_mday, now.tm_hour, now.tm_min, now.tm_sec);
    return text;
}

void forget_the_time(void)
{
    set_clock("Sat 2000-01-01 00:00:00");
}

static int length_of_month(void)
{
    static const int lengths[] = { 31, 28, 31, 30, 31, 30,
                                   31, 31, 30, 31, 30, 31 };

    /* 1901 to 2099: every fourth year is a leap year */
    return lengths[now.tm_mon] + (now.tm_mon == 1 && now.tm_year % 4 == 0);
}

/* A digit wheel: true when it has gone round */
static bool turn(int *wheel, int first, int count)
{
    if (++*wheel < first + count)
        return false;
    *wheel = first;
    return true;
}

static void next_day(void)
{
    now.tm_wday = (now.tm_wday + 1) % 7;
    if (turn(&now.tm_mday, 1, length_of_month()) && turn(&now.tm_mon, 0, 12))
        now.tm_year++;
}

static void next_second(void)
{
    if (turn(&now.tm_sec, 0, 60) && turn(&now.tm_min, 0, 60) &&
        turn(&now.tm_hour, 0, 24))
        next_day();
}

/* ---- time goes by ---- */

void pass_ticks(int ticks)
{
    player_tick = (long)((unsigned long)player_tick + ticks);
    for (ticks_of_second += ticks; ticks_of_second >= HZ; ticks_of_second -= HZ)
        next_second();
}

void pass(int seconds)
{
    for (int i = 0; i < seconds; i++)
        pass_ticks(HZ);
}

void switch_off_for(int seconds)
{
    pass(seconds);
    player_tick = 0;
}

/* ---- the card, with room for one file ---- */

static char card_file[4096];
static size_t card_file_size;

bool ui_saved_load(struct ui_saved *saved)
{
    size_t size = saved->parts[0].size;

    if (card_file_size != size)
        return false;
    memcpy(saved->parts[0].data, card_file, size);
    return true;
}

enum ui_file_result ui_saved_store(struct ui_saved *saved)
{
    card_file_size = saved->parts[0].size;
    memcpy(card_file, saved->parts[0].data, card_file_size);
    return UI_FILE_SAVED;
}

/* ---- the rest ---- */

static struct tm *get_time(void)
{
    return &now;
}

static const char *english(int id)
{
    (void)id;
    return "dAY";
}

/* Any sum that changes with the data will do */
static uint32_t sum_of(const void *data, uint32_t size, uint32_t sum)
{
    for (uint32_t i = 0; i < size; i++)
        sum = sum * 31 + ((const uint8_t *)data)[i];
    return sum;
}

static void beep(unsigned frequency, unsigned duration, unsigned volume)
{
    (void)frequency, (void)duration, (void)volume;
    beeps_played++;
}

static void light_up(void)
{
}

static const struct test_api api = {
    .get_time = get_time, .mktime = rockbox_mktime,
    .current_tick = &player_tick, .global_settings = &user_settings,
    .str = english, .crc_32 = sum_of,
    .snprintf = snprintf, .strlen = strlen, .strcpy = strcpy,
    .strlcpy = strlcpy, .strlcat = strlcat,
    .beep_play = beep, .backlight_on = light_up,
};
const struct test_api *rb = &api;
