/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Checks what Calendar knows on a PC; see the Makefile beside it.
 *
 *     calendar_test                known cases, and random changes to the
 *                                  user's events against a list of them
 *     calendar_test dates          every day of 1970-2099, for check.py
 *     calendar_test rules          reads "DTSTART RRULE" lines, for check.py
 *     calendar_test zones          reads times in UTC, for check.py
 *     calendar_test load DIR KIB   loads a card and says what is in it
 */
#include "support.h"
#include "../ics.h"
#include "../ics_rule.h"
#include "../memo.h"
#include "../store.h"

static int checks, failures;
static char memory[256 * 1024];
static char text[256 * 1024];

static void check(bool is_right, const char *what)
{
    checks++;
    if (is_right)
        return;
    failures++;
    printf("FAILED: %s\n", what);
}

static int day(int year, int month, int day_of_month)
{
    return day_from_date((struct date){ year, month, day_of_month });
}

/* ---- for check.py ---- */

static void print_dates(void)
{
    for (int i = day(1970, 1, 1); i <= day(2099, 12, 31); i++) {
        struct date date = date_from_day(i);
        printf("%d %04d-%02d-%02d %d %d %d\n", i, date.year, date.month,
               date.day, weekday_of(i), iso_week_of(i),
               day_from_date(date) == i);
    }
}

static struct ics_reader ics;

/* The first event of a text */
static struct item *read_ics_text(const char *source, const struct zone *zone)
{
    static const struct zone no_zone;
    int used, length = strlen(source);

    ics_start(&ics, zone ? zone : &no_zone, 0);
    if (ics_read(&ics, source, length, &used) || ics_finish(&ics))
        return &ics.item;
    return NULL;
}

/* The days of the rule up to 2099, 60 at most, or "unread" */
static void print_rule_days(const char *start, const char *rule)
{
    static char event[2000];
    struct item *item;
    int next, limit;

    snprintf(event, sizeof(event), "BEGIN:VEVENT\nDTSTART:%s\nRRULE:%s\n"
             "END:VEVENT\n", start, rule);
    item = read_ics_text(event, NULL);
    if (!item || (item->problems & PROBLEM_RULE)) {
        puts("unread");
        return;
    }
    limit = item->last_start == NO_DAY ? LAST_DAY
                                       : MIN(item->last_start, LAST_DAY);
    next = item->start.day - 1;
    for (int i = 0; i < 60; i++) {
        next = repeat_next(&item->repeat, item->start.day, next + 1, limit);
        if (next == NO_DAY)
            break;
        printf("%d ", next);
    }
    puts("");
}

static void print_rules(void)
{
    static char line[1000];
    char start[40], rule[900];

    while (fgets(line, sizeof(line), stdin))
        if (sscanf(line, "%39s %899s", start, rule) == 2)
            print_rule_days(start, rule);
}

/* Each time in Berlin and in New York */
static void print_zones(void)
{
    const struct zone zones[] = {
        { true, 60, SUMMER_EUROPE }, { true, -300, SUMMER_NORTH_AMERICA },
    };
    char line[40];

    while (fgets(line, sizeof(line), stdin)) {
        struct moment utc;
        bool is_utc;

        line[strcspn(line, "\n")] = '\0';
        if (!ics_moment_read(&utc, &is_utc, line))
            continue;
        for (int i = 0; i < 2; i++) {
            struct moment local = zone_from_utc(&zones[i], utc);
            printf("%d %d ", local.day, local.minute);
        }
        puts("");
    }
}

/* ---- a card ---- */

static void load(int kib, const struct zone *zone)
{
    static const struct zone no_zone;

    store_open(memory, kib * 1024, day(2026, 12, 22));
    store_start_loading(zone ? zone : &no_zone);
    while (store_load(10))
        ;
}

static void print_card(const char *directory, int kib)
{
    struct occurrence list[40];
    int count;

    set_card(directory);
    load(kib, NULL);
    for (int i = 0; i < store_source_count(); i++) {
        const struct source *source = store_source(i);
        printf("%-20s %5d events, unread: %d rules %d dates %d events, "
               "%d left out%s\n", source->label, source->events,
               source->unread_rules, source->unread_dates,
               source->unread_events, source->left_out,
               source->is_unreadable ? ", unreadable" : "");
    }
    count = store_collect(day(2026, 12, 22), LAST_DAY, list, 40);
    for (int i = 0; i < count; i++) {
        struct date date = date_from_day(list[i].day);
        const struct item *item = store_read(list[i].event);
        printf("%04d-%02d-%02d %5d %s\n", date.year, date.month, date.day,
               event_minute(list[i].event), item ? item->title : "(gone)");
    }
}

/* ---- known cases ---- */

static void check_months(void)
{
    check(add_months(day(2027, 1, 31), 1) == day(2027, 2, 28), "to February");
    check(add_months(day(2028, 3, 31), -1) == day(2028, 2, 29), "back to it");
    check(add_months(day(2026, 12, 5), 1) == day(2027, 1, 5), "next year");
    check(add_months(day(2026, 1, 5), -13) == day(2024, 12, 5), "13 back");
    check(month_start(day(2026, 12, 22)) == day(2026, 12, 1), "month_start");
}

static bool is_on(int event_count, int on_day)
{
    struct occurrence list[10];

    return store_collect(on_day, on_day, list, 10) == event_count;
}

static void check_memos(void)
{
    static const char memos[] =
        "0101202640Weekly on a Friday\n"
        "3101202651On the 31st\n"
        "2902200002Born on a leap day\n"
        "2212202613Once\r\n"
        "\n"
        "what is this\n"
        "20122026-10Weekly on a Sunday\n"
        "2412202632";                    /* no text and no end */

    remove_card_file(EVENTS_FILE);
    write_card_file(MEMO_FILE, memos, strlen(memos));
    load(64, NULL);
    check(store_event_count() == 6, "six memos");
    check(store_source(0)->unread_events == 1, "one that is none");
    check(is_on(1, day(2027, 1, 8)), "weekly: its weekday counts");
    check(is_on(3, day(2027, 2, 28)),
          "31st and leap day in February, and a Sunday");
    check(is_on(2, day(2025, 2, 28)) == false, "nothing before it begins");
    check(is_on(1, day(2025, 2, 28)), "leap day in another year");
    check(is_on(0, day(2024, 2, 28)) && is_on(1, day(2024, 2, 29)),
          "leap day in a leap year");
    check(store_read(2)->counts_years && !store_read(2)->is_birthday,
          "a yearly memo counts years");

    /* what isn't touched stays as it is, byte for byte */
    check(store_delete(3) == UI_FILE_SAVED, "delete");
    read_card_file(MEMO_FILE, text, sizeof(text));
    check(strstr(text, "what is this\n") && strstr(text, "-10Weekly") &&
          !strstr(text, "Once") &&
          strlen(text) == strlen(memos) - strlen("2212202613Once\r\n"),
          "only the one line went");
}

static struct item new_item(const char *title, struct date start,
                            enum repeat_choice choice, int minute)
{
    struct item item;

    item_clear(&item);
    snprintf(item.title, TITLE_SIZE, "%s", title);
    item.start = (struct moment){ day_from_date(start), minute };
    item.repeat = repeat_from_choice(choice, start);
    item.counts_years = choice == REPEAT_YEARLY;
    return item;
}

static void check_files_of_events(void)
{
    struct item item = new_item("Rent", (struct date){ 2026, 1, 31 },
                                REPEAT_MONTHLY, ALL_DAY);

    remove_card_file(EVENTS_FILE);
    write_card_file(MEMO_FILE, "2412202632Eve", 13);
    load(64, NULL);
    check(store_add(&item) == UI_FILE_SAVED, "add a memo");
    read_card_file(MEMO_FILE, text, sizeof(text));
    check(!strcmp(text, "2412202632Eve\n3101202651Rent\n"),
          "after a line without an end");

    item.start.minute = 9 * 60;
    check(store_change(store_event_count() - 1, &item) == UI_FILE_SAVED,
          "give it a time");
    read_card_file(MEMO_FILE, text, sizeof(text));
    check(!strcmp(text, "2412202632Eve\n"), "it has left the memos");
    check(read_card_file(EVENTS_FILE, text, sizeof(text)) > 0 &&
          strstr(text, "RRULE:FREQ=MONTHLY;BYMONTHDAY=-1\r\n") &&
          strstr(text, "END:VEVENT\r\nEND:VCALENDAR\r\n"),
          "and is in the other file");
    check(is_on(1, day(2027, 2, 28)), "still on the last day");
}

static void check_full_card(void)
{
    static char before[1000], after[1000];
    struct item item = new_item("New", (struct date){ 2026, 12, 24 },
                                REPEAT_ONCE, ALL_DAY);

    write_card_file(MEMO_FILE, "2412202632Eve\n", 14);
    load(64, NULL);
    read_card_file(MEMO_FILE, before, sizeof(before));
    bool was_added = false;
    for (int room = 0; !was_added; room++) {
        check(room < 200, "it fits at last");
        bytes_until_full = room;
        was_added = store_add(&item) == UI_FILE_SAVED;
        bytes_until_full = -1;
        read_card_file(MEMO_FILE, after, sizeof(after));
        check(was_added || !strcmp(before, after),
              "a full card changes nothing");
    }
    check(!rb->file_exists(MEMO_FILE ".saving"), "nothing is left behind");

    remove_card_file(MEMO_FILE);
    remove_card_file(EVENTS_FILE);
    write_card_file(MEMO_FILE ".saving", "2412202632Eve\n", 14);
    load(64, NULL);
    check(store_event_count() == 0 &&
          !rb->file_exists(MEMO_FILE ".saving"), "one that never was whole");
}

static void check_ics(void)
{
    const struct zone berlin = { true, 60, SUMMER_EUROPE };
    struct item *item;

    item = read_ics_text("BEGIN:VEVENT\r\nSUMMARY:Lunch\\, at\r\n  the\\nsea"
                         "\r\nDTSTART:20260701T100000Z\r\nDTEND:20260701T1130"
                         "00Z\r\nBEGIN:VALARM\r\nSUMMARY:No\r\nEND:VALARM\r\n"
                         "LOCATION:Here\r\nEND:VEVENT\r\n", &berlin);
    check(item && !strcmp(item->title, "Lunch, at the sea"), "folded text");
    check(item->start.minute == 12 * 60 && item->end.minute == 13 * 60 + 30 &&
          item->time_basis == TIME_OF_USER, "UTC in summer");
    check(!strcmp(item->place, "Here"), "place");

    item = read_ics_text("BEGIN:VEVENT\nDTSTART:20261231T233000Z\nRRULE:"
                         "FREQ=MONTHLY;BYMONTHDAY=-1\nEND:VEVENT\n", &berlin);
    check(item->start.day == day(2027, 1, 1) && item->start.minute == 30,
          "UTC past midnight");
    check(repeat_next(&item->repeat, item->start.day, day(2027, 1, 2),
                      LAST_DAY) == day(2027, 2, 1), "its rule moves with it");

    item = read_ics_text("BEGIN:VEVENT\nDTSTART;TZID=\"Asia/Tokyo\":20261231T2"
                         "33000\nDURATION:PT1H\nEND:VEVENT\n", &berlin);
    check(item->start.minute == 23 * 60 + 30 &&
          item->time_basis == TIME_IN_ZONE &&
          !strcmp(item->zone, "Asia/Tokyo"), "a named zone stays");
    check(item->end.day == day(2027, 1, 1) && item->end.minute == 30,
          "duration");

    item = read_ics_text("BEGIN:VEVENT\nDTSTART;VALUE=DATE:20261224\nDTEND;"
                         "VALUE=DATE:20261227\nEND:VEVENT\n", NULL);
    check(item->end.day == day(2026, 12, 26), "the end is the day after");

    item = read_ics_text("BEGIN:VEVENT\nDTSTART;X-APPLE-OMIT-YEAR=1604;VALUE="
                         "DATE:16040229\nRRULE:FREQ=YEARLY\nCATEGORIES:"
                         "BIRTHDAY\nEND:VEVENT\n", NULL);
    check(item->start.day == day(1904, 2, 29) && item->year_is_unknown &&
          item->is_birthday && !item->counts_years, "no year of birth");

    item = read_ics_text("BEGIN:VEVENT\nDTSTART:20261224\nRRULE:FREQ=HOURLY\n"
                         "END:VEVENT\n", NULL);
    check(item->problems == PROBLEM_RULE && item->repeat.frequency == ONCE,
          "a rule that can't be read");
}

static void check_changed_days(void)
{
    static const char calendar[] =
        "BEGIN:VCALENDAR\nX-WR-CALNAME:Work\n"
        "BEGIN:VEVENT\nUID:a\nRECURRENCE-ID:20261229T090000\n"
        "DTSTART:20261230T100000\nSUMMARY:Moved\nEND:VEVENT\n"
        "BEGIN:VEVENT\nUID:a\nDTSTART:20261222T090000\nRRULE:FREQ=WEEKLY\n"
        "EXDATE:20270105T090000,20270112T090000\nSUMMARY:Team\nEND:VEVENT\n"
        "BEGIN:VEVENT\nUID:a\nRECURRENCE-ID:20270119T090000\nSTATUS:CANCELLED"
        "\nDTSTART:20270119T090000\nEND:VEVENT\nEND:VCALENDAR\n";

    remove_card_file(MEMO_FILE);
    remove_card_file(EVENTS_FILE);
    write_card_file("/Calendar/work.ics", calendar, strlen(calendar));
    load(64, NULL);
    check(!strcmp(store_source(2)->label, "Work"), "the calendar's name");
    check(is_on(1, day(2026, 12, 22)) && is_on(0, day(2026, 12, 29)) &&
          is_on(1, day(2026, 12, 30)) && is_on(0, day(2027, 1, 5)) &&
          is_on(0, day(2027, 1, 12)) && is_on(0, day(2027, 1, 19)) &&
          is_on(1, day(2027, 1, 26)), "days that were changed");
    remove_card_file("/Calendar/work.ics");
}

/* ---- random changes against a list ---- */

#define MOST_ITEMS 60

static struct item model[MOST_ITEMS];
static int model_count;

static struct item random_item(void)
{
    static const char *const titles[] = {
        "A", "Dentist; bring card, please", "back\\slash", "\xc3\xa4\xc3\xb6 "
        "\xe2\x82\xac and a rather long title that goes on and on until it has "
        "to be folded \xc3\xa4\xc3\xb6\xc3\xbc\xe2\x82\xac\xe2\x82\xac", "",
    };
    struct date start = { 1971 + rand() % 128, 1 + rand() % 12, 0 };
    enum repeat_choice choice = rand() % REPEAT_CHOICES;
    struct item item;

    start.day = 1 + rand() % ui_days_in_month(start.year, start.month);
    item = new_item(titles[rand() % 5], start, choice,
                    rand() % 2 ? ALL_DAY : rand() % MINUTES_PER_DAY);
    if (choice == REPEAT_YEARLY && rand() % 2) {
        item.is_birthday = true;
        item.start.minute = ALL_DAY;
        if (rand() % 2) {
            start.year = 1904;
            start.day = MIN(start.day, ui_days_in_month(1904, start.month));
            item.start.day = day_from_date(start);
            item.repeat = repeat_from_choice(choice, start);
            item.year_is_unknown = true;
            item.counts_years = false;
        }
    }
    return item;
}

static bool is_same(const struct item *a, const struct item *b)
{
    return !strcmp(a->title, b->title) && a->start.day == b->start.day &&
           a->start.minute == b->start.minute &&
           a->is_birthday == b->is_birthday &&
           a->year_is_unknown == b->year_is_unknown &&
           a->counts_years == b->counts_years &&
           !memcmp(&a->repeat, &b->repeat, sizeof(a->repeat));
}

static int find_in_model(const struct item *item)
{
    for (int i = 0; i < model_count; i++)
        if (is_same(&model[i], item))
            return i;
    return -1;
}

static void check_against_model(void)
{
    static struct item left[MOST_ITEMS];
    int left_count = model_count;

    memcpy(left, model, sizeof(left));
    check(store_event_count() == model_count, "as many events");
    for (int i = 0; i < store_event_count(); i++) {
        const struct item *item = store_read(i);
        int place = item ? find_in_model(item) : -1;
        check(place >= 0, "an event as it was saved");
        if (place >= 0)
            model[place] = model[--model_count];
    }
    model_count = left_count;
    memcpy(model, left, sizeof(left));
}

static void change_something(void)
{
    struct item item = random_item(), old;
    int event = model_count ? rand() % model_count : 0, place;

    if (model_count < 10 || (model_count < MOST_ITEMS && rand() % 3 == 0)) {
        check(store_add(&item) == UI_FILE_SAVED, "add");
        model[model_count++] = item;
        return;
    }
    old = *store_read(event);
    place = find_in_model(&old);
    if (place < 0)
        return;
    if (rand() % 2) {
        check(store_delete(event) == UI_FILE_SAVED, "delete");
        model[place] = model[--model_count];
    } else {
        check(store_change(event, &item) == UI_FILE_SAVED, "change");
        model[place] = item;
    }
}

static void check_random_changes(int seed)
{
    srand(seed);
    model_count = 0;
    remove_card_file(MEMO_FILE);
    remove_card_file(EVENTS_FILE);
    load(64, NULL);
    for (int i = 0; i < 300; i++) {
        change_something();
        check_against_model();
        if (i % 20 == 0) {
            load(64, NULL);
            check_against_model();
        }
    }
}

int main(int count, char **arguments)
{
    if (count > 1 && !strcmp(arguments[1], "dates"))
        print_dates();
    else if (count > 1 && !strcmp(arguments[1], "rules"))
        print_rules();
    else if (count > 1 && !strcmp(arguments[1], "zones"))
        print_zones();
    else if (count > 3 && !strcmp(arguments[1], "load"))
        print_card(arguments[2], atoi(arguments[3]));
    else {
        set_card("card");
        check_months();
        check_memos();
        check_files_of_events();
        check_full_card();
        check_ics();
        check_changed_days();
        for (int seed = 0; seed < 40; seed++)
            check_random_changes(seed);
        printf("%d checks, %d failed\n", checks, failures);
    }
    return failures != 0;
}
