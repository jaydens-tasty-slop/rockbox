/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ics_rule.h"

#define MAX_INTERVAL 9999
#define MAX_COUNT    99999

static const char weekday_codes[7][3] = {
    "MO", "TU", "WE", "TH", "FR", "SA", "SU"
};

static const struct { const char *name; enum frequency frequency; }
frequencies[] = {
    { "DAILY", DAILY }, { "WEEKLY", WEEKLY },
    { "MONTHLY", MONTHLY }, { "YEARLY", YEARLY },
};

/* ---- pieces of text ---- */

char *take_piece(char **text, char separator)
{
    char *piece = *text, *end = piece;

    if (!piece)
        return NULL;
    while (*end && *end != separator)
        end++;
    *text = *end ? end + 1 : NULL;
    *end = '\0';
    return piece;
}

/* A number from -most to most but not 0, which is all the text; 0: wrong */
static int read_number(const char *text, int most)
{
    int sign = *text == '-' ? -1 : 1;
    int digits, number;

    if (*text == '-' || *text == '+')
        text++;
    digits = rb->strlen(text);
    if (digits < 1 || digits > 5)
        return 0;
    number = read_digits(text, digits);
    return number > 0 && number <= most ? sign * number : 0;
}

bool ics_moment_read(struct moment *moment, bool *is_utc, const char *text)
{
    int length = rb->strlen(text);
    struct date date;

    if (length != 8 && length != 15 && length != 16)
        return false;
    date = (struct date){ read_digits(text, 4), read_digits(text + 4, 2),
                          read_digits(text + 6, 2) };
    if (!date_is_valid(date))
        return false;
    *moment = (struct moment){ day_from_date(date), ALL_DAY };
    *is_utc = false;
    if (length == 8)
        return true;

    int hour = read_digits(text + 9, 2), minute = read_digits(text + 11, 2);
    if (text[8] != 'T' || hour < 0 || hour > 23 || minute < 0 || minute > 59 ||
        read_digits(text + 13, 2) < 0)
        return false;
    moment->minute = hour * 60 + minute;
    *is_utc = length == 16;
    return length == 15 || text[15] == 'Z';
}

/* ---- the parts of a rule ---- */

static bool read_frequency(struct ics_rule *rule, char *value)
{
    for (unsigned i = 0; i < ARRAYLEN(frequencies); i++)
        if (!rb->strcasecmp(value, frequencies[i].name))
            rule->repeat.frequency = frequencies[i].frequency;
    return rule->repeat.frequency != ONCE;
}

static bool read_interval(struct ics_rule *rule, char *value)
{
    int interval = read_number(value, MAX_INTERVAL);

    rule->repeat.interval = MAX(interval, 0);
    return interval > 0;
}

static bool read_count(struct ics_rule *rule, char *value)
{
    rule->count = read_number(value, MAX_COUNT);
    return rule->count > 0;
}

static bool read_until(struct ics_rule *rule, char *value)
{
    return ics_moment_read(&rule->until, &rule->until_is_utc, value);
}

static int weekday_from_code(const char *code)
{
    for (int i = 0; i < 7; i++)
        if (!rb->strcasecmp(code, weekday_codes[i]))
            return i;
    return -1;
}

/* The bit of "2nd" or "-1st" in repeat.ordinals; 0: wrong */
static int ordinal_bit(int ordinal)
{
    if (ordinal > 0)
        return 1 << (ordinal - 1);
    return ordinal < 0 ? 1 << (FIRST_LAST_ORDINAL - ordinal - 1) : 0;
}

/* "MO,WE" or "2TU" or "1SA,1SU". The set of weekdays and the set of ordinals
 * are kept apart, so each must go with each: "1MO,2TU" can't be said. */
static bool read_weekdays(struct ics_rule *rule, char *value)
{
    struct repeat *repeat = &rule->repeat;
    int plain = 0, with_ordinal = 0;
    char *piece;

    while ((piece = take_piece(&value, ','))) {
        int length = rb->strlen(piece), weekday, bit;

        if (length < 2 ||
            (weekday = weekday_from_code(piece + length - 2)) < 0)
            return false;
        repeat->weekdays |= 1 << weekday;
        piece[length - 2] = '\0';
        if (!piece[0]) {
            plain++;
            continue;
        }
        bit = ordinal_bit(read_number(piece, 5));
        repeat->ordinals |= bit;
        with_ordinal++;
        if (!bit)
            return false;
    }
    return with_ordinal == 0 ||
           (plain == 0 && with_ordinal ==
            __builtin_popcount(repeat->weekdays) *
            __builtin_popcount(repeat->ordinals));
}

static bool read_month_days(struct ics_rule *rule, char *value)
{
    char *piece;

    while ((piece = take_piece(&value, ','))) {
        int day = read_number(piece, 31);

        if (day > 0)
            rule->repeat.month_days |= 1u << (day - 1);
        else if (day < 0)
            rule->repeat.last_days |= 1u << (-day - 1);
        else
            return false;
    }
    return true;
}

static bool read_months(struct ics_rule *rule, char *value)
{
    char *piece;

    while ((piece = take_piece(&value, ','))) {
        int month = read_number(piece, 12);

        if (month <= 0)
            return false;
        rule->repeat.months |= 1 << (month - 1);
    }
    return true;
}

static bool read_position(struct ics_rule *rule, char *value)
{
    rule->repeat.position = read_number(value, 31);
    return rule->repeat.position != 0;
}

static bool read_week_start(struct ics_rule *rule, char *value)
{
    int weekday = weekday_from_code(value);

    rule->repeat.week_start = MAX(weekday, 0);
    return weekday >= 0;
}

static const struct {
    const char *name;
    bool (*read)(struct ics_rule *rule, char *value);
} parts[] = {
    { "FREQ", read_frequency }, { "INTERVAL", read_interval },
    { "COUNT", read_count }, { "UNTIL", read_until },
    { "BYDAY", read_weekdays }, { "BYMONTHDAY", read_month_days },
    { "BYMONTH", read_months }, { "BYSETPOS", read_position },
    { "WKST", read_week_start },
};

/* ---- whole rules ---- */

/* Do the parts make a rule that means here what it means in the file? */
static bool is_supported(const struct ics_rule *rule)
{
    const struct repeat *repeat = &rule->repeat;
    bool by_month = repeat->frequency == MONTHLY ||
                    (repeat->frequency == YEARLY && repeat->months);
    bool one_month = repeat->frequency == MONTHLY ||
                     (repeat->frequency == YEARLY &&
                      __builtin_popcount(repeat->months) == 1);

    if (repeat->frequency == ONCE || (rule->count && rule->until.day != NO_DAY))
        return false;
    if (repeat->ordinals && !by_month)  /* "the 20th Monday of the year" */
        return false;
    if (repeat->position && !one_month)
        return false;
    return repeat->frequency != WEEKLY ||
           (!repeat->month_days && !repeat->last_days);
}

static bool read_part(struct ics_rule *rule, char *part)
{
    char *name = take_piece(&part, '=');

    for (unsigned i = 0; part && i < ARRAYLEN(parts); i++)
        if (!rb->strcasecmp(name, parts[i].name))
            return parts[i].read(rule, part);
    return false;
}

bool ics_rule_read(struct ics_rule *rule, char *text)
{
    char *part;

    memset(rule, 0, sizeof(*rule));
    rule->repeat.interval = 1;
    rule->until.day = NO_DAY;
    while ((part = take_piece(&text, ';')))
        if (part[0] && !read_part(rule, part))
            return false;
    return is_supported(rule);
}

/* ---- writing: only what repeat_from_choice() makes ---- */

static void append_month_days(char *text, int size,
                              const struct repeat *repeat)
{
    const char *separator = ";BYMONTHDAY=";
    char number[16];

    for (int day = 1; day <= 31; day++) {
        if (!(repeat->month_days & (1u << (day - 1))))
            continue;
        rb->snprintf(number, sizeof(number), "%s%d", separator, day);
        rb->strlcat(text, number, size);
        separator = ",";
    }
    if (repeat->last_days)
        rb->strlcat(text, ";BYMONTHDAY=-1", size);
}

void ics_rule_write(char *text, int size, const struct repeat *repeat)
{
    char part[24];

    rb->snprintf(text, size, "FREQ=%s",
                 frequencies[repeat->frequency - 1].name);
    if (repeat->interval > 1) {
        rb->snprintf(part, sizeof(part), ";INTERVAL=%d", repeat->interval);
        rb->strlcat(text, part, size);
    }
    if (repeat->months) {
        rb->snprintf(part, sizeof(part), ";BYMONTH=%d",
                     __builtin_ctz(repeat->months) + 1);
        rb->strlcat(text, part, size);
    }
    append_month_days(text, size, repeat);
    if (repeat->position) {
        rb->snprintf(part, sizeof(part), ";BYSETPOS=%d", repeat->position);
        rb->strlcat(text, part, size);
    }
}
