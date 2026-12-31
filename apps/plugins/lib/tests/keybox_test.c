/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Keybox's passwords: a cut at any write, a full card or one that fails for a
 * moment leaves the old list or the new one. Its screens are played here. */
#include "screens.h"
#include "lib/ui/ui_files.h"

#include "../../keybox.c"
#include "../md5.c"

static void run_keybox(const struct input *inputs)
{
    set_inputs(inputs);
    plugin_start(NULL);
}

/* ---- the test ---- */

#define ENTER { MENU, 0, NULL }
#define EXIT { MENU, 3, NULL }
#define LEAVE { KEY, ACTION_STD_CANCEL, NULL }
#define PASSWORD { TYPE, 0, "Sesame" }
#define ADD(title, name, password) { KEY, ACTION_STD_CONTEXT, NULL }, \
    { MENU, 0, NULL }, { TYPE, 0, title }, { TYPE, 0, name }, \
    { TYPE, 0, password }

enum { NEITHER, OLD, NEW, NO_FILE, WRONG_PASSWORD, REFUSED, IN_CLEAR };

static long failures, tried;
static const char *what;
static long when;
static int length, start_list;          /* entries at the start */
static unsigned char before[CARD_IMAGE], after[CARD_IMAGE], empty_card[CARD_IMAGE];

static void check(bool is_good, const char *wanted)
{
    tried++;
    if (is_good || failures++ >= 20)
        return;
    printf("FAILED: %s: %s, at %ld, %d calls\n", what, wanted, when, length);
}

/* The list is the old one, or the new one with "Bank" in it? */
static int look_at_list(void)
{
    const struct pw_entry *entry = pw_list.first.next;
    int others = 0, banks = 0;

    for (int i = 0; i < pw_list.num_entries; i++, entry = entry->next) {
        if (!strcmp(entry->title, "Bank"))
            banks += !strcmp(entry->name, "me") &&
                     !strcmp(entry->password, "Tr0ub4dor");
        else
            others += !strcmp(entry->title, "Mail") &&
                      !strcmp(entry->name, "someone") &&
                      !strcmp(entry->password, "hunter2");
    }
    return others != start_list || pw_list.num_entries != others + banks ||
           banks > 1 ? NEITHER : banks ? NEW : OLD;
}

static int found_list;
static void look(void) { found_list = look_at_list(); }

/* No file on the card may hold a password in clear */
static bool is_in_clear(const char *path)
{
    static char text[sizeof(buffer) + 100];
    int file = open(path, O_RDONLY), size;

    if (file < 0)
        return false;
    size = read(file, text, sizeof(text));
    close(file);
    return size > 0 && (memmem(text, size, "Tr0ub4dor", 9) ||
                        memmem(text, size, "hunter2", 7) ||
                        memmem(text, size, "Sesame", 6));
}

static int start_and_look(void)
{
    static const struct input inputs[] = { ENTER, PASSWORD, LEAVE, EXIT };

    if (is_in_clear(KEYBOX_FILE) || is_in_clear(KEYBOX_FILE UI_FILE_UNFINISHED))
        return IN_CLEAR;
    if (!file_exists(KEYBOX_FILE) &&
        !file_exists(KEYBOX_FILE UI_FILE_UNFINISHED))
        return NO_FILE;
    before_leaving = look;
    found_list = REFUSED;
    if (start_list == 0) {
        /* the new file may be forgotten: then a new password is asked for */
        if (!ui_file_recover(KEYBOX_FILE))
            return REFUSED;
        if (!file_exists(KEYBOX_FILE))
            return NO_FILE;
    }
    run_keybox(inputs);
    if (file_exists(KEYBOX_FILE UI_FILE_UNFINISHED))
        return NEITHER;
    return found_list;
}

static int try_wrong_password(void)
{
    static const struct input inputs[] = {
        ENTER, { TYPE, 0, "Simsim" }, EXIT };

    run_keybox(inputs);
    return strcmp(last_splash, "Wrong password") ? NEITHER : WRONG_PASSWORD;
}

static int make_list(void)
{
    static struct input inputs[4 + 5 * MAX_ENTRIES + 2] = {
        ENTER, PASSWORD, PASSWORD };
    static const struct input add[] = { ADD("Mail", "someone", "hunter2") };
    int count = 3;

    for (int i = 0; i < start_list; i++, count += ARRAYLEN(add))
        memcpy(inputs + count, add, sizeof(add));
    inputs[count++] = (struct input)LEAVE;
    inputs[count] = (struct input)EXIT;
    run_keybox(inputs);
    return was_asked ? NEITHER : OLD;
}

static void fail_from_now(void)
{
    if (length)
        failing_calls = (struct calls){ calls + when, calls + when + length };
    before_leaving = NULL;
}

/* NEW: it says that it is saved, OLD: it says that it isn't */
static int add_bank(void)
{
    static const struct input old[] = {
        ENTER, PASSWORD, ADD("Bank", "me", "Tr0ub4dor"), LEAVE, EXIT };
    static const struct input new[] = {
        ENTER, PASSWORD, PASSWORD, ADD("Bank", "me", "Tr0ub4dor"), LEAVE,
        EXIT };

    before_leaving = fail_from_now;
    run_keybox(start_list ? old : new);
    failing_calls = (struct calls){ 0, 0 };
    return was_asked ? OLD : NEW;
}

static int add_and_try_again(void)
{
    answers = 1;
    return add_bank();
}

static int reset_it(void)
{
    static const struct input inputs[] = { { MENU, 1, NULL }, EXIT };

    answers = 1;                        /* yes */
    run_keybox(inputs);
    return file_exists(KEYBOX_FILE) ||
           file_exists(KEYBOX_FILE UI_FILE_UNFINISHED) ? OLD : NO_FILE;
}

/* NO_FILE: it says that it is reset */
static int reset_with_faults(void)
{
    static const struct input inputs[] = { { MENU, 1, NULL }, EXIT };

    answers = 1;                        /* yes */
    after_yes = fail_from_now;
    run_keybox(inputs);
    failing_calls = (struct calls){ 0, 0 };
    return strcmp(last_splash, "Keybox reset.") ? OLD : NO_FILE;
}

static void try_list(int entries)
{
    static const int lengths[] = { 1, 3, 8, 30, 100000 };
    int old = entries ? OLD : NO_FILE, result, found, olds = 0, news = 0;
    long writes;

    start_list = entries, length = 0, when = 0;
    card_put_back(empty_card);
    what = "a list";
    if (entries)
        check(in_child(make_list, -1, NULL) == OLD, "it is made");
    card_copy(before);
    check(in_child(start_and_look, -1, NULL) == old, "it is read");
    if (entries)
        check(in_child(try_wrong_password, -1, NULL) == WRONG_PASSWORD,
              "a wrong password");
    check(in_child(add_bank, -1, &writes) == NEW, "it is saved");
    check(in_child(start_and_look, -1, NULL) == NEW, "the new one is read");
    check(in_child(try_wrong_password, -1, NULL) == WRONG_PASSWORD,
          "a wrong password with the new one");

    what = "a cut";
    for (when = 0; when < writes; when++) {
        card_put_back(before);
        in_child(add_bank, when, NULL);
        found = in_child(start_and_look, -1, NULL);
        check(found == old || found == NEW, "the old or the new list");
        check(!card_problem(), "the card");
        olds += found == old, news += found == NEW;

        card_put_back(before);
        in_child(add_bank, when, NULL);
        check(in_child(reset_it, -1, NULL) == NO_FILE, "a reset after it");
    }

    what = "a call fails";
    for (unsigned i = 0; i < ARRAYLEN(lengths); i++)
        for (when = 0; when < 150; when++) {
            length = lengths[i];
            card_put_back(before);
            result = in_child(add_bank, -1, NULL);
            found = in_child(start_and_look, -1, NULL);
            check(result == NEW ? found == NEW : found == old || found == NEW,
                  "what it said");
            card_put_back(before);
            result = in_child(add_and_try_again, -1, NULL);
            check(result == NEW || result == OLD, "a second try");
            check(in_child(start_and_look, -1, NULL) == NEW,
                  "saved at the second try");
        }

    what = "a reset fails";
    for (unsigned i = 0; i < ARRAYLEN(lengths); i++)
        for (when = 0; when < 12; when++) {
            length = lengths[i];
            card_put_back(before);
            result = in_child(reset_with_faults, -1, NULL);
            found = in_child(start_and_look, -1, NULL);
            check(found == (result == NO_FILE ? NO_FILE : old), "what it said");
        }
    length = 0;

    what = "a full card";
    for (when = 0; when < 20; when++) {
        card_put_back(before);
        card_fill(when);
        result = in_child(add_bank, -1, NULL);
        found = in_child(start_and_look, -1, NULL);
        check(result == NEW ? found == NEW : found == old, "what it said");
    }
    printf("%d entries: %ld cuts, %d old, %d new\n", entries, writes, olds,
           news);
}

/* Made before ui_files.c was used here: "Mail", "someone", "hunter2" */
static const unsigned char old_file[] = {
#include "keybox_old.h"
};

static int put_old_file(void)
{
    int file = open(KEYBOX_FILE, O_WRONLY | O_CREAT | O_TRUNC);

    write(file, old_file, sizeof(old_file));
    close(file);
    return OLD;
}

/* ---- several visits in one start, against a list of its own ---- */

struct account { char title[FIELD_LEN], name[FIELD_LEN], password[FIELD_LEN]; };
struct accounts { int count; struct account all[MAX_ENTRIES + 1]; };

enum { VISITS = 5, CHANGES = 8 };
static struct accounts wanted, at_visit[VISITS + 1];
static struct input script[VISITS * (3 + 5 * CHANGES) + 5 * MAX_ENTRIES + 10];
static int script_length, visits, seen_visits, wrong_visits;

static const char *text_of(const char *format, int number)
{
    static char texts[4 * MAX_ENTRIES + 200][FIELD_LEN];
    static int next;
    char *text = texts[next++ % ARRAYLEN(texts)];

    snprintf(text, FIELD_LEN, format, number);
    return text;
}

static void do_next(int kind, int number, const char *text)
{
    script[script_length++] = (struct input){ kind, number, text };
}

static void begin_script(void)
{
    script_length = visits = seen_visits = wrong_visits = 0;
    wanted.count = 0;
    do_next(MENU, 0, NULL);
    do_next(TYPE, 0, "Sesame");
    do_next(TYPE, 0, "Sesame");
}

static void enter_again(void)
{
    do_next(MENU, 0, NULL);
    do_next(TYPE, 0, "Sesame");
}

static void leave_list(void)
{
    do_next(KEY, ACTION_STD_CANCEL, NULL);
    at_visit[visits++] = wanted;
}

/* A new one comes behind the one that is selected */
static void add_account(int place, const char *title, int number)
{
    struct account new;
    int to = wanted.count ? place + 1 : 0;

    memset(&new, 0, sizeof(new));
    strcpy(new.title, *title ? title : "-");
    strcpy(new.name, text_of(number % 4 ? "n%d" : "", number));
    strcpy(new.password, text_of(number % 5 ? "p%d" : "", number));
    memmove(wanted.all + to + 1, wanted.all + to,
            (wanted.count++ - to) * sizeof(new));
    wanted.all[to] = new;
    do_next(KEY, ACTION_STD_CONTEXT, text_of("%d", place));
    do_next(MENU, 0, NULL);
    do_next(TYPE, 0, title);
    do_next(TYPE, 0, text_of(number % 4 ? "n%d" : "", number));
    do_next(TYPE, 0, text_of(number % 5 ? "p%d" : "", number));
}

static void delete_account(int place)
{
    do_next(KEY, ACTION_STD_CONTEXT, text_of("%d", place));
    do_next(MENU, 4, NULL);
    wanted.count--;
    memmove(wanted.all + place, wanted.all + place + 1,
            (wanted.count - place) * sizeof(wanted.all[0]));
}

static void rename_account(int place, const char *title)
{
    do_next(KEY, ACTION_STD_CONTEXT, text_of("%d", place));
    do_next(MENU, 1, NULL);
    do_next(TYPE, 0, title);
    strcpy(wanted.all[place].title, *title ? title : "-");
}

static bool is_list(const struct accounts *list)
{
    const struct pw_entry *entry = pw_list.first.next;

    if (pw_list.num_entries != list->count)
        return false;
    for (int i = 0; i < list->count; i++, entry = entry->next)
        if (!entry || strcmp(entry->title, list->all[i].title) ||
            strcmp(entry->name, list->all[i].name) ||
            strcmp(entry->password, list->all[i].password))
            return false;
    return true;
}

static void look_at_visit(void)
{
    wrong_visits += !is_list(&at_visit[seen_visits++]);
}

static bool is_all_clear(const void *memory, size_t size)
{
    const char *byte = memory;

    while (size && !*byte)
        byte++, size--;
    return size == 0;
}

static int run_script(void)
{
    do_next(MENU, 3, NULL);
    before_leaving = look_at_visit;
    run_keybox(script);
    /* and nothing is left in the memory */
    if (!is_all_clear(buffer, sizeof(buffer)) ||
        !is_all_clear(pw_list.entries, sizeof(pw_list.entries)) ||
        !is_all_clear(master_pw, sizeof(master_pw)) ||
        !is_all_clear(typed_pw, sizeof(typed_pw)) ||
        !is_all_clear(&key, sizeof(key)) ||
        !is_all_clear(&pwhash, sizeof(pwhash)))
        return IN_CLEAR;
    return seen_visits == visits && !wrong_visits ? OLD : NEITHER;
}

/* Files from before empty titles were filled in. The last entry of one needs
 * more than 4 characters: else it looks like the end of the list. */
static int empty_title;

static void empty_a_title(void)
{
    if (seen_visits == 0)
        pw_list.entries[empty_title].title[0] = '\0';
    look_at_visit();
}

static int run_with_old_title(void)
{
    do_next(MENU, 3, NULL);
    before_leaving = empty_a_title;
    run_keybox(script);
    /* the first visit's look came after the title was emptied */
    return seen_visits == visits && wrong_visits == 1 ? OLD : NEITHER;
}

static void try_old_titles(void)
{
    static const int sizes[] = { 1, 2, 3, 20, 94, 95, 96 };

    what = "an old empty title";
    for (unsigned i = 0; i < ARRAYLEN(sizes); i++)
        for (int where = 0; where < 3; where++) {
            int size = length = sizes[i];

            when = empty_title =
                where == 0 ? 0 : where == 1 ? size / 2 : size - 1;
            card_put_back(empty_card);
            begin_script();
            for (int n = 0; n < size; n++)
                add_account(n ? n - 1 : 0, text_of("t%d", n), 1001);
            leave_list();
            strcpy(wanted.all[empty_title].title, "-");
            enter_again(), leave_list();
            check(in_child(run_with_old_title, -1, NULL) == OLD,
                  "all are read");
        }
}

static void try_places(void)
{
    static const int sizes[] = { 1, 2, 3, 20, 94, 95, 96 };

    what = "one is deleted";
    for (unsigned i = 0; i < ARRAYLEN(sizes); i++)
        for (int where = 0; where < 3; where++)
            for (int no_title = 0; no_title < 2; no_title++) {
                int size = length = sizes[i];
                int place = where == 0 ? 0 : where == 1 ? size / 2 : size - 1;

                when = place;
                card_put_back(empty_card);
                begin_script();
                for (int n = 0; n < size; n++)
                    add_account(n ? n - 1 : 0, no_title && n == place ? "" :
                                text_of("t%d", n), n);
                leave_list();
                enter_again(), leave_list();
                enter_again(), delete_account(place), leave_list();
                if (size > 1) {
                    enter_again();
                    add_account(size - 2, "last", 7);
                    leave_list();
                }
                enter_again(), leave_list();
                check(in_child(run_script, -1, NULL) == OLD,
                      no_title ? "without a title" : "the others stay");
            }
}

static void try_random_visits(void)
{
    what = "several visits";
    for (when = 0; when < 1500; when++) {
        int count = 2 + rand() % (VISITS - 1);

        length = count;
        card_put_back(empty_card);
        begin_script();
        add_account(0, "first", when);
        while (count--) {
            for (int left = rand() % CHANGES; left > 0; left--) {
                int place = wanted.count ? rand() % wanted.count : 0;
                int what_to_do = rand() % 10;
                const char *title = text_of(rand() % 4 ? "t%d" : "", rand());

                if (what_to_do < 5 || !wanted.count)
                    add_account(place, title, rand() % 1000);
                else if (what_to_do < 7)
                    rename_account(place, title);
                else
                    delete_account(place);
            }
            leave_list();
            if (count)
                enter_again();
        }
        check(in_child(run_script, -1, NULL) == OLD, "each finds its list");
    }
}

/* ---- the card fails while the list is opened ---- */

static struct calls reads;
static int shown_entries;
static void count_entries(void) { shown_entries = pw_list.num_entries; }

static int open_and_delete_one(void)
{
    static const struct input inputs[] = { ENTER, PASSWORD,
        { KEY, ACTION_STD_CONTEXT, "0" }, { MENU, 4, NULL }, LEAVE, EXIT };

    card_failing_reads = (struct calls){ card_reads + reads.from,
                                         card_reads + reads.to };
    if (length)
        failing_calls = (struct calls){ calls + when, calls + when + length };
    shown_entries = start_list - 1;
    before_leaving = count_entries;
    run_keybox(inputs);
    return shown_entries == start_list - 1 ? OLD : NEITHER;
}

static int count_list(void)
{
    static const struct input inputs[] = { ENTER, PASSWORD, LEAVE, EXIT };

    shown_entries = -1;
    before_leaving = count_entries;
    run_keybox(inputs);
    return shown_entries >= start_list - 1 ? OLD : NEITHER;
}

static void try_bad_reads(void)
{
    static const int sizes[] = { 1, 20, 60, 95 };

    for (unsigned i = 0; i < ARRAYLEN(sizes); i++) {
        start_list = sizes[i];
        card_put_back(empty_card);
        length = 0, reads = (struct calls){ 0, 0 };
        in_child(make_list, -1, NULL);
        card_copy(before);
        for (when = 0; when < 60; when++)
            for (int many = 1; many <= 8; many++) {
                what = "a sector can't be read";
                length = 0;
                reads = (struct calls){ when, when + many };
                card_put_back(before);
                check(in_child(open_and_delete_one, -1, NULL) != NEITHER,
                      "no part of the list");
                check(in_child(count_list, -1, NULL) == OLD, "all are there");
                what = "a call fails at the start";
                length = many;
                reads = (struct calls){ 0, 0 };
                card_put_back(before);
                check(in_child(open_and_delete_one, -1, NULL) != NEITHER,
                      "no part of the list");
                check(in_child(count_list, -1, NULL) == OLD, "all are there");
            }
    }
    length = 0;
}

/* ---- files that were cut short ---- */

static int put_short_file(void)
{
    int file = open(KEYBOX_FILE, O_WRONLY | O_CREAT | O_TRUNC);

    write(file, old_file, when);
    close(file);
    return OLD;
}

static int open_short_file(void)
{
    static const struct input new[] = { ENTER, PASSWORD, PASSWORD, LEAVE,
                                        EXIT };
    static const struct input damaged[] = { ENTER, EXIT };

    run_keybox(when ? damaged : new);
    if (when && strcmp(last_splash, "The file is damaged"))
        return NEITHER;
    return OLD;
}

static void try_short_files(void)
{
    what = "a short file";
    for (when = 0; when < HEADER_LEN; when++) {
        card_put_back(empty_card);
        in_child(put_short_file, -1, NULL);
        card_copy(before);
        check(in_child(open_short_file, -1, NULL) == OLD, "it is told");
        card_copy(after);
        check(!memcmp(before, after, sizeof(before)), "it stays");
    }
}

int main(void)
{
    static const int sizes[] = { 0, 1, 20, 95 };

    card_make();
    card_copy(empty_card);

    what = "an old file", start_list = 1;
    in_child(put_old_file, -1, NULL);
    check(in_child(start_and_look, -1, NULL) == OLD, "it is read");
    check(in_child(add_bank, -1, NULL) == NEW, "it is saved");
    check(in_child(start_and_look, -1, NULL) == NEW, "and read again");

    for (unsigned i = 0; i < ARRAYLEN(sizes); i++)
        try_list(sizes[i]);
    try_places();
    try_old_titles();
    try_random_visits();
    try_bad_reads();
    try_short_files();
    printf("keybox: %ld checks, %ld failed\n", tried, failures);
    return failures != 0;
}
