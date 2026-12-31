/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "texts.h"
#include "calendar.h"
#include "plugintexts/calendarapp.h"

/* ---- dates and times ---- */

_Static_assert(CALENDAR_SUNDAY - CALENDAR_MONDAY == 6, "a name is missing");
_Static_assert(CALENDAR_DECEMBER - CALENDAR_JANUARY == 11, "a name is missing");

const char *weekday_name(int day)
{
    return ui_tr(CALENDAR_MONDAY + weekday_of(day));
}

const char *weekday_short_name(int day)
{
    return ui_weekday((weekday_of(day) + 1) % 7);
}

const char *month_name(int month)
{
    return ui_tr(CALENDAR_JANUARY + month - 1);
}

static struct tm tm_from_day(int day)
{
    struct date date = date_from_day(day);

    return (struct tm){
        .tm_year = date.year - 1900, .tm_mon = date.month - 1,
        .tm_mday = date.day, .tm_wday = (weekday_of(day) + 1) % 7,
    };
}

void format_full_day(char text[DATE_TEXT], int day)
{
    struct tm time = tm_from_day(day);

    ui_format_day_year(text, &time);
}

void format_day(char text[DATE_TEXT], int day)
{
    struct tm time = tm_from_day(day);

    if (now.is_set && time.tm_year == tm_from_day(now.day).tm_year)
        ui_format_day(text, &time);
    else
        ui_format_day_year(text, &time);
}

static void format_day_and_month(char text[DATE_TEXT], ui_text_id format,
                                 struct date date, const char *month)
{
    char number[4];

    rb->snprintf(number, sizeof(number), "%d", date.day);
    ui_format(text, DATE_TEXT, ui_tr(format), number, month);
}

void format_day_of_month(char text[DATE_TEXT], struct date date)
{
    format_day_and_month(text, CALENDAR_DAY_MONTH, date,
                         ui_month(date.month - 1));
}

void format_day_of_long_month(char text[DATE_TEXT], struct date date)
{
    format_day_and_month(text, CALENDAR_DAY_LONG_MONTH, date,
                         month_name(date.month));
}

void format_month(char text[DATE_TEXT], struct date date, const char *month)
{
    char year[8];

    rb->snprintf(year, sizeof(year), "%d", date.year);
    ui_format(text, DATE_TEXT, ui_tr(CALENDAR_MONTH_YEAR), month, year);
}

const char *day_nickname(int day)
{
    static const ui_text_id names[] = {
        CALENDAR_YESTERDAY, CALENDAR_TODAY, CALENDAR_TOMORROW
    };
    int index = day - now.day + 1;

    return now.is_set && index >= 0 && index < (int)ARRAYLEN(names)
           ? ui_tr(names[index]) : "";
}

void format_clock_time(char text[DATE_TEXT], int minute)
{
    ui_format_clock(text, DATE_TEXT, minute / 60, minute % 60);
}

void format_offset(char text[DATE_TEXT], int minutes)
{
    int size = abs(minutes), length;

    length = rb->snprintf(text, DATE_TEXT, "UTC%c%d", minutes < 0 ? '-' : '+',
                          size / 60);
    if (size % 60)
        rb->snprintf(text + length, DATE_TEXT - length, ":%02d", size % 60);
}

/* ---- events in rows ---- */

static struct event_text texts[KEPT_TEXTS];
static int next_text;

void event_texts_forget(void)
{
    for (int i = 0; i < KEPT_TEXTS; i++)
        texts[i].event = -1;
}

static void fill_text(struct event_text *text, const struct item *item)
{
    text->start = item->start;
    text->end = item->end;
    text->is_birthday = item->is_birthday;
    text->repeats = item->repeat.frequency != ONCE;
    text->is_in_utc = item->time_basis == TIME_IN_UTC;
    text->counts_from = item->counts_years
                      ? date_from_day(item->start.day).year : 0;
    copy_text(text->title, sizeof(text->title), item->title,
              rb->strlen(item->title));
    copy_text(text->place, sizeof(text->place), item->place,
              rb->strlen(item->place));
}

const struct event_text *event_text(int event)
{
    struct event_text *text;
    const struct item *item;

    for (int i = 0; i < KEPT_TEXTS; i++)
        if (texts[i].event == event)
            return &texts[i];

    text = &texts[next_text];
    next_text = (next_text + 1) % KEPT_TEXTS;
    memset(text, 0, sizeof(*text));
    text->event = event;
    text->end.day = NO_DAY;
    item = store_read(event);
    if (item)
        fill_text(text, item);
    text->is_unreadable = !item;
    return text;
}

const char *event_title(const struct event_text *text)
{
    if (text->title[0])
        return text->title;
    return ui_tr(text->is_unreadable ? CALENDAR_UNREADABLE
                                     : CALENDAR_NO_TITLE);
}

/* `how` puts what there is, {1}, and the addition, {2}, together */
static void add(char text[DETAIL_TEXT], int how, const char *addition)
{
    char before[DETAIL_TEXT];

    rb->strcpy(before, text);
    ui_format(text, DETAIL_TEXT, ui_tr(how), before, addition);
}

void add_part(char text[DETAIL_TEXT], const char *part)
{
    if (!text[0])
        rb->strlcpy(text, part, DETAIL_TEXT);
    else if (part[0])
        add(text, CALENDAR_AND_PART, part);
}

/* The days or the time it goes on for */
static void add_end(char text[DETAIL_TEXT], const struct event_text *event)
{
    char part[DATE_TEXT];

    if (event->end.day == NO_DAY)
        return;
    if (event->end.day == event->start.day) {
        bool is_narrow = UI_SMALL || rb->global_settings->timeformat;

        if (is_narrow || event->end.minute <= event->start.minute)
            return;
        rb->strlcat(text, " - ", DETAIL_TEXT);
        format_clock_time(part, event->end.minute);
        rb->strlcat(text, part, DETAIL_TEXT);
    } else if (event->repeats) {
        int days = event->end.day - event->start.day + 1;
        rb->snprintf(part, sizeof(part), ui_plural(CALENDAR_DAYS, days), days);
        add_part(text, part);
    } else {
        struct tm last_day = tm_from_day(event->end.day);
        ui_format_day(part, &last_day);
        add(text, CALENDAR_FROM_TO, part);
    }
}

void format_years(char text[DATE_TEXT], const struct event_text *event,
                  int day)
{
    int years = date_from_day(day).year - event->counts_from;
    int words = event->is_birthday ? CALENDAR_YEARS_OLD : CALENDAR_YEARS;

    text[0] = '\0';
    if (event->counts_from && years > 0)
        rb->snprintf(text, DATE_TEXT, ui_plural(words, years), years);
}

void format_detail(char text[DETAIL_TEXT], const struct event_text *event,
                   int day)
{
    char part[DATE_TEXT];

    if (event->is_birthday)
        rb->strlcpy(text, ui_tr(CALENDAR_BIRTHDAY), DETAIL_TEXT);
    else if (event->start.minute == ALL_DAY)
        rb->strlcpy(text, ui_tr(CALENDAR_ALL_DAY), DETAIL_TEXT);
    else {
        format_clock_time(part, event->start.minute);
        rb->strlcpy(text, part, DETAIL_TEXT);
    }
    add_end(text, event);
    if (event->is_in_utc)
        rb->strlcat(text, " UTC", DETAIL_TEXT);
    format_years(part, event, day);
    add_part(text, part);
    add_part(text, event->place);
}

bool event_is_past(const struct event_text *event, int day)
{
    int end = event->start.minute;

    if (!now.is_set || day != now.day)
        return now.is_set && day < now.day;
    if (end == ALL_DAY)
        return false;
    if (event->end.day == event->start.day)
        end = event->end.minute;
    else if (event->end.day != NO_DAY)
        return false;                   /* it goes on after today */
    return end < now.minute;
}

/* ---- rules ---- */

/* "Every week", "Every 3 weeks" */
static void format_interval(char text[DETAIL_TEXT], const struct repeat *repeat)
{
    static const ui_text_id each[] = {
        [ONCE] = CALENDAR_ONCE, [DAILY] = CALENDAR_EVERY_DAY,
        [WEEKLY] = CALENDAR_EVERY_WEEK, [MONTHLY] = CALENDAR_EVERY_MONTH,
        [YEARLY] = CALENDAR_EVERY_YEAR,
    };
    static const ui_text_id several[] = {
        [ONCE] = CALENDAR_ONCE, [DAILY] = CALENDAR_EVERY_DAYS,
        [WEEKLY] = CALENDAR_EVERY_WEEKS, [MONTHLY] = CALENDAR_EVERY_MONTHS,
        [YEARLY] = CALENDAR_EVERY_YEARS,
    };

    if (repeat->frequency == ONCE || repeat->interval == 1)
        rb->strlcpy(text, ui_tr(each[repeat->frequency]), DETAIL_TEXT);
    else
        rb->snprintf(text, DETAIL_TEXT,
                     ui_plural(several[repeat->frequency], repeat->interval),
                     repeat->interval);
}

/* "2nd and last" */
static void format_ordinals(char text[DETAIL_TEXT], int ordinals)
{
    const int count = CALENDAR_FIFTH_LAST - CALENDAR_FIRST + 1;

    text[0] = '\0';
    for (int i = 0; i < count; i++) {
        const char *name = ui_tr(CALENDAR_FIRST + i);

        if (!(ordinals & (1 << i)))
            continue;
        if (text[0])
            add(text, CALENDAR_AND, name);
        else
            rb->strlcpy(text, name, DETAIL_TEXT);
    }
}

/* "Mon, Wed" */
static void format_weekdays(char text[DETAIL_TEXT], const struct repeat *repeat)
{
    text[0] = '\0';
    for (int i = 0; i < 7; i++)
        if (repeat->weekdays & (1 << i))
            add_part(text, ui_weekday((i + repeat->day_shift + 7 + 1) % 7));
}

void format_repeat(char text[DETAIL_TEXT], const struct repeat *repeat)
{
    char interval[DETAIL_TEXT], ordinals[DETAIL_TEXT], weekdays[DETAIL_TEXT];

    format_interval(text, repeat);
    if (!repeat->weekdays)
        return;
    rb->strcpy(interval, text);
    format_weekdays(weekdays, repeat);
    if (repeat->ordinals) {
        format_ordinals(ordinals, repeat->ordinals);
        ui_format(text, DETAIL_TEXT, ui_tr(CALENDAR_REPEAT_ORDINALS), interval,
                  ordinals, weekdays);
    } else
        ui_format(text, DETAIL_TEXT, ui_tr(CALENDAR_REPEAT_WEEKDAYS), interval,
                  weekdays);
}
