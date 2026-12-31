/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "import.h"
#include "lib/ui/ui_utf8.h"

static struct import_work *work;

enum line_state {
    LINE_READ, LINE_TOO_LONG, LINE_NOT_TEXT, LINE_END, LINE_FAILS
};

/* The line without its end, which is CR, LF or both: rb->read_line() leaves
 * CRs out and says nothing about zeros, and so makes one line of two */
static enum line_state read_whole_line(int file, bool *ended_with_cr)
{
    enum line_state state = LINE_READ;
    int length = 0, got;
    bool is_first = true;
    char c;

    while ((got = rb->read(file, &c, 1)) == 1) {
        bool is_end_of_cr = is_first && *ended_with_cr && c == '\n';

        is_first = false;
        *ended_with_cr = c == '\r';
        if (is_end_of_cr)
            continue;
        if (c == '\n' || c == '\r')
            break;
        if (!c)
            state = LINE_NOT_TEXT;
        else if (length == IMPORT_LINE_SIZE - 1)
            state = LINE_TOO_LONG;
        else
            work->line[length++] = c;
    }
    work->line[length] = '\0';
    if (got < 0)
        return LINE_FAILS;
    return got == 0 && length == 0 && state == LINE_READ ? LINE_END : state;
}

static void add_problem(struct import_report *report, int number, int problem)
{
    if (report->problem_count < MOST_PROBLEMS) {
        report->problems[report->problem_count].line = number;
        report->problems[report->problem_count].problem = problem;
    }
    report->problem_count++;
}

/* ---- names ---- */

static bool is_same_secret(const struct account *a, const struct account *b)
{
    return a->secret_length == b->secret_length &&
           a->secret_length > 0 && a->secret_length <= SECRET_SIZE &&
           !rb->memcmp(a->secret, b->secret, a->secret_length);
}

/* IMPORT_HERE, or in what they differ. The one here may be further on: it has
 * made codes since the file was written. */
static int compare(const struct account *here, const struct account *other)
{
    if (here->is_timed != other->is_timed)
        return IMPORT_OTHER_TYPE;
    if (here->digits != other->digits)
        return IMPORT_OTHER_DIGITS;
    if (here->is_timed && account_period(here) != account_period(other))
        return IMPORT_OTHER_PERIOD;
    if (!here->is_timed && here->counter_or_period < other->counter_or_period)
        return IMPORT_HIGHER_COUNTER;
    return IMPORT_HERE;
}

int import_find_or_name(struct account *account)
{
    char wanted[NAME_SIZE], ending[8];
    int other;

    rb->strlcpy(wanted, account->name, sizeof(wanted));
    for (int i = 2; (other = accounts_find(account->name)) >= 0; i++) {
        if (is_same_secret(&accounts.of[other], account))
            return compare(&accounts.of[other], account);
        int ending_length = rb->snprintf(ending, sizeof(ending), " %d", i);
        int room = NAME_SIZE - 1 - ending_length;
        room = ui_utf8_cut(wanted, room);
        rb->snprintf(account->name, NAME_SIZE, "%.*s%s", room, wanted,
                     ending);
    }
    return IMPORT_NEW;
}

/* ---- the file ---- */

static bool is_blank(const char *text)
{
    while (*text == ' ' || *text == '\t')
        text++;
    return !*text;
}

/* The account in the line; false: there is none, and that is in the report
 * unless the line is blank */
static bool read_account(struct import_report *report, int number,
                         struct account *account)
{
    static const char byte_order_mark[] = "\xef\xbb\xbf";
    bool has_mark = number == 1 && !rb->strncmp(work->line, byte_order_mark, 3);
    char *text = work->line + (has_mark ? 3 : 0);
    enum otpauth_result result;

    if (is_blank(text))
        return false;
    result = otpauth_read(text, account);
    if (result != OTPAUTH_GOOD)
        add_problem(report, number, result);
    return result == OTPAUTH_GOOD;
}

static int count_before;

static void add_line(struct import_report *report, int number)
{
    int found;

    if (!read_account(report, number, &work->from_text))
        return;
    found = import_find_or_name(&work->from_text);
    if (found == IMPORT_HERE)
        report->here_already++;
    else if (found != IMPORT_NEW)
        add_problem(report, number, found);
    else if (!accounts_append(&work->from_text))
        add_problem(report, number, IMPORT_NO_ROOM);
    else
        report->added++;
}

/* Is the line's account in the accounts' file? One that was added has the
 * line's counter there; one that was here may be further on. */
static void check_line(struct import_report *report, int number)
{
    struct account *wanted = &work->from_text, *found = &work->from_card;
    int index;

    if (!read_account(report, number, wanted))
        return;
    if (import_find_or_name(wanted) != IMPORT_HERE) {
        report->is_on_card = false;
        return;
    }
    index = accounts_find(wanted->name);
    if (!accounts_read_saved(index, found) ||
        rb->strcmp(found->name, wanted->name) ||
        !is_same_secret(found, wanted) ||
        compare(found, wanted) != IMPORT_HERE ||
        (index >= count_before &&
         found->counter_or_period != wanted->counter_or_period))
        report->is_on_card = false;
}

/* false: the file can't be read to its end */
static bool for_each_line(const char *path, struct import_report *report,
                          void (*use)(struct import_report *, int))
{
    int file = rb->open(path, O_RDONLY);
    enum line_state state = LINE_FAILS;
    bool ended_with_cr = false;

    for (int number = 1; file >= 0; number++) {
        state = read_whole_line(file, &ended_with_cr);
        if (state == LINE_END || state == LINE_FAILS)
            break;
        if (state == LINE_READ)
            use(report, number);
        else
            add_problem(report, number, state == LINE_TOO_LONG
                                        ? IMPORT_LINE_TOO_LONG
                                        : IMPORT_NOT_TEXT);
    }
    if (file >= 0)
        rb->close(file);
    return state == LINE_END;
}

/* Both files are read again: what is in memory proves nothing */
static bool check_card(const char *path, struct import_report *report)
{
    report->is_on_card = accounts_are_on_card();
    return for_each_line(path, report, check_line) && report->is_on_card;
}

void import_file(const char *path, struct import_report *report,
                 struct import_work *memory)
{
    work = memory;
    count_before = accounts.count;
    memset(report, 0, sizeof(*report));
    report->is_read = for_each_line(path, report, add_line);

    if (!report->is_read)
        accounts.count = count_before;
    else if (report->added > 0)
        report->saving = accounts_save_added(count_before);
    if (report->is_read && report->saving == ACCOUNTS_SAVED &&
        report->problem_count == 0)
        report->is_on_card = check_card(path, report);
    memset(work, 0, sizeof(*work));     /* secrets */
}

bool import_is_complete(const struct import_report *report)
{
    return report->is_read && report->saving == ACCOUNTS_SAVED &&
           report->problem_count == 0 && report->is_on_card &&
           report->added + report->here_already > 0;
}
