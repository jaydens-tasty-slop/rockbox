/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Keybox's file: the old plugin reads what this one writes and the other way
 * round, a cut at any write or a card that fails leaves the old list or the
 * new one, and a damaged file is never written over. */
#include "player.h"
#include "old_keybox.h"
#include "../ui/ui_files.h"
#include <sys/mman.h>

static struct { long failures, tried; } *counts;    /* all processes' */
static const char *what;
static long when;
static int length;                      /* so many calls fail */
static unsigned char before[CARD_IMAGE], empty_card[CARD_IMAGE];

static void check(bool is_good, const char *wanted)
{
    counts->tried++;
    if (is_good || counts->failures++ >= 20)
        return;
    printf("FAILED: %s: %s, at %ld, %d calls\n", what, wanted, when, length);
}

/* A part of the test with an empty card, in a start of its own */
static void run(int (*part)(void), const char *name, long number)
{
    what = name, when = number;
    card_put_back(empty_card);
    srand(number);
    check(in_child(part, -1, NULL) == 0, "it comes to its end");
}

/* ---- lists ---- */

struct list {
    char password[FIELD_SIZE];
    int count;
    struct vault_entry of[MOST_ENTRIES];
};
static struct list wanted, found;

static void random_text(char text[FIELD_SIZE], int least)
{
    int size = least + rand() % (FIELD_SIZE - least);

    memset(text, 0, FIELD_SIZE);
    if (rand() % 4 == 0)
        size = MIN(size, least + rand() % 4);
    for (int i = 0; i < size; i++)
        text[i] = 1 + rand() % 255;
}

static void set_text(char text[FIELD_SIZE], const char *to)
{
    memset(text, 0, FIELD_SIZE);
    strcpy(text, to);
}

static void random_list(struct list *list, int count)
{
    memset(list, 0, sizeof(*list));
    random_text(list->password, 0);
    list->count = count;
    for (int i = 0; i < count; i++) {
        random_text(list->of[i].title, 1);
        if (!strcmp(list->of[i].title, "-"))        /* in the file: none */
            list->of[i].title[0] = '+';
        random_text(list->of[i].user, 0);
        random_text(list->of[i].password, 0);
    }
}

static bool is_vault(const struct list *list)
{
    return vault.is_open && vault.count == list->count &&
           !memcmp(vault.of, list->of, list->count * sizeof(struct vault_entry));
}

static void save_new(const struct list *list)
{
    check(vault_look() == FILE_NONE, "no file");
    check(vault_create(list->password) == VAULT_SAVED, "it is made");
    for (int i = 0; i < list->count; i++)
        check(vault_add(&list->of[i]) == VAULT_SAVED, "it is added");
}

/* ---- with the old plugin ---- */

static int old_to_new(void)
{
    int count = when;

    random_list(&wanted, count);
    old_save(wanted.password, wanted.of, count);
    check(vault_look() == FILE_LOCKED, "a file");
    check(vault_open("no") == VAULT_WRONG_PASSWORD, "a wrong password");
    check(!vault.is_open, "stays locked");
    check(vault_open(wanted.password) == VAULT_OPENED, "it opens");
    check(is_vault(&wanted) && !vault.is_cut_off, "the same list");
    vault_lock();
    fflush(stdout);
    return 0;
}

static int new_to_old(void)
{
    int count = when;

    random_list(&wanted, count);
    save_new(&wanted);
    check(old_load("no", found.of) == -1, "a wrong password");
    memset(&found, 0, sizeof(found));
    found.count = old_load(wanted.password, found.of);
    check(found.count == count && !memcmp(found.of, wanted.of,
                                          sizeof(found.of)), "the same list");
    if (count == MOST_TO_ADD)
        check(vault_add(&wanted.of[0]) == VAULT_NOT_SAVED, "no 95th");
    vault_lock();
    fflush(stdout);
    return 0;
}

/* An entry without a title hid all behind it */
static int empty_titles(void)
{
    random_list(&wanted, 5);
    set_text(wanted.of[4].password, "long enough");
    memset(wanted.of[0].title, 0, FIELD_SIZE);
    memset(wanted.of[4].title, 0, FIELD_SIZE);
    old_save(wanted.password, wanted.of, 5);
    vault_look();
    check(vault_open(wanted.password) == VAULT_OPENED, "it opens");
    check(is_vault(&wanted), "all are found");
    check(vault_replace(1, &wanted.of[1]) == VAULT_SAVED, "saved");
    check(old_load(wanted.password, found.of) == 5, "the old one sees them");
    vault_lock();
    check(vault_open(wanted.password) == VAULT_OPENED, "again");
    check(is_vault(&wanted), "still without a title");
    vault_lock();
    fflush(stdout);
    return 0;
}

/* ---- each change, as one step ---- */

static struct list after;
static enum vault_result do_add(void) { return vault_add(&after.of[after.count - 1]); }
static enum vault_result do_replace(void) { return vault_replace(1, &after.of[1]); }
static enum vault_result do_remove(void) { return vault_remove(1); }
static enum vault_result do_password(void) { return vault_change_password(after.password); }
static enum vault_result do_create(void) { return vault_create(after.password); }

static enum vault_result (*change)(void);

enum { NEITHER = 10, OLD, NEW };

static int run_change(void)
{
    if (change == do_create)
        vault_look();
    else if (vault_look() != FILE_LOCKED ||
             vault_open(wanted.password) != VAULT_OPENED)
        return NEITHER;
    if (length)
        failing_calls = (struct calls){ calls + when, calls + when + length };
    return change();
}

/* The vault itself is what it says, too */
static int change_and_compare(void)
{
    int result = run_change();
    bool has_change = result == VAULT_SAVED || result == VAULT_HALF_SAVED;

    if (has_change)
        return is_vault(&after) && vault_has_password(after.password)
               ? result : NEITHER;
    return change == do_create ? (vault.is_open ? NEITHER : result)
           : is_vault(&wanted) && vault_has_password(wanted.password)
               ? result : NEITHER;
}

static int see_which(void)
{
    enum vault_file file = vault_look();

    if (file == FILE_NONE)
        return change == do_create ? OLD : NEITHER;
    if (file != FILE_LOCKED || file_exists(KEYBOX_FILE UI_FILE_UNFINISHED))
        return NEITHER;
    if (vault_open(after.password) == VAULT_OPENED && is_vault(&after))
        return vault.is_cut_off ? NEITHER : NEW;
    if (vault_open(wanted.password) == VAULT_OPENED && is_vault(&wanted))
        return vault.is_cut_off ? NEITHER : OLD;
    return NEITHER;
}

static int make_wanted(void)
{
    old_save(wanted.password, wanted.of, wanted.count);
    return 0;
}

static int reset_it(void)
{
    if (length)
        failing_calls = (struct calls){ calls + when, calls + when + length };
    return vault_reset();
}

static void try_change(const char *name, enum vault_result (*the_change)(void))
{
    static const int lengths[] = { 1, 3, 8, 30, 100000 };
    long writes, cuts;
    int result, now, olds = 0, news = 0;

    what = name, change = the_change;
    when = length = 0;
    card_put_back(empty_card);
    if (change != do_create)
        in_child(make_wanted, -1, NULL);
    card_copy(before);
    check(in_child(change_and_compare, -1, &writes) == VAULT_SAVED, "saved");
    check(in_child(see_which, -1, NULL) == NEW, "the new one");
    cuts = writes;

    for (when = 0; when < cuts; when++) {
        card_put_back(before);
        in_child(run_change, when, NULL);
        now = in_child(see_which, -1, NULL);
        check(now == OLD || now == NEW, "a cut: the old or the new list");
        check(!card_problem(), "the card");
        olds += now == OLD, news += now == NEW;
        if (when % 5 == 0) {
            card_put_back(before);
            in_child(run_change, when, NULL);
            check(in_child(reset_it, -1, NULL), "a reset after a cut");
            check(!file_exists(KEYBOX_FILE), "is gone");
        }
    }
    for (unsigned i = 0; i < ARRAYLEN(lengths); i++)
        for (when = 0; when < 60; when++) {
            length = lengths[i];
            card_put_back(before);
            result = in_child(change_and_compare, -1, NULL);
            now = in_child(see_which, -1, NULL);
            check(result != NEITHER, "failing calls: the vault");
            check(result == VAULT_SAVED ? now == NEW :
                  result == VAULT_HALF_SAVED ? now == NEW || now == OLD :
                  now == OLD, "failing calls: what it said");
        }
    length = 0;
    for (when = 0; when < 30; when++) {
        card_put_back(before);
        card_fill(when);
        result = in_child(change_and_compare, -1, NULL);
        now = in_child(see_which, -1, NULL);
        check(result != NEITHER && (result == VAULT_SAVED ? now == NEW
                                                          : now == OLD),
              "a full card");
    }
    printf("%s: %ld cuts, %d old, %d new\n", name, cuts, olds, news);
}

static void try_changes(void)
{
    srand(7);
    random_list(&wanted, 40);
    after = wanted;
    random_text(after.of[after.count].title, 1);
    random_text(after.of[after.count++].password, 1);
    try_change("add", do_add);
    after = wanted;
    random_text(after.of[1].title, 1);
    try_change("replace", do_replace);
    after = wanted;
    memmove(after.of + 1, after.of + 2, --after.count * sizeof(after.of[0]));
    try_change("remove", do_remove);
    after = wanted;
    strcpy(after.password, "another one");
    try_change("password", do_password);
    memset(&after, 0, sizeof(after));
    strcpy(after.password, "the first");
    try_change("create", do_create);
}

/* ---- damaged files ---- */

static void put(const void *data, size_t size)
{
    int file = open(KEYBOX_FILE, O_WRONLY | O_CREAT | O_TRUNC);

    write(file, data, size);
    close(file);
}

static bool file_is(const void *data, size_t size)
{
    static unsigned char now[20000];
    int file = open(KEYBOX_FILE, O_RDONLY);
    size_t got = read(file, now, sizeof(now));

    close(file);
    return got == size && !memcmp(now, data, size);
}

static size_t get(unsigned char *data, size_t most)
{
    int file = open(KEYBOX_FILE, O_RDONLY);
    size_t size = read(file, data, most);

    close(file);
    return size;
}

static int cut_files(void)
{
    static unsigned char whole[10000];
    size_t size;
    int told = 0;

    random_list(&wanted, 12);
    for (int i = 0; i < 12; i++)        /* none can look like the end */
        set_text(wanted.of[i].title, "Title");
    old_save(wanted.password, wanted.of, 12);
    size = get(whole, sizeof(whole));
    for (when = 0; when < (long)size; when++) {
        enum vault_file file;

        put(whole, when);
        file = vault_look();
        check(file == (when == 0 ? FILE_NONE : when < 24 ? FILE_TOO_SHORT
                                                         : FILE_LOCKED),
              "what it is");
        if (when > 0 && file == FILE_TOO_SHORT)
            check(vault_create("a new one") == VAULT_CHANGED_OUTSIDE,
                  "no new one over it");
        if (file == FILE_LOCKED) {
            check(vault_open(wanted.password) == VAULT_OPENED, "it opens");
            check(!memcmp(vault.of, wanted.of, vault.count *
                          sizeof(struct vault_entry)), "whole entries only");
            told += vault.is_cut_off;
            check(vault.is_cut_off, "it says so");
        }
        if (when)
            check(file_is(whole, when), "the file stays");
        vault_lock();
    }
    printf("cut files: %d of %d told\n", told, (int)size - 24);

    what = "a longer file";
    memset(whole + size, 7, 100);
    put(whole, size + 100);
    vault_look();
    check(vault_open(wanted.password) == VAULT_OPENED && vault.count >= 12,
          "opens");
    vault_lock();
    fflush(stdout);
    return 0;
}

static int random_files(void)
{
    static unsigned char data[12000];

    for (when = 0; when < 2000; when++) {
        size_t size = rand() % (when % 2 ? sizeof(data) : 200);

        /* a right password, and then anything */
        random_list(&wanted, 0);
        old_save(wanted.password, wanted.of, 0);
        get(data, 32);
        for (size_t i = 24; i < size; i++)
            data[i] = rand();
        put(data, size);
        if (vault_look() != FILE_LOCKED)
            continue;
        check(vault_open(wanted.password) == VAULT_OPENED, "it opens");
        check(vault.count >= 0 && vault.count <= MOST_ENTRIES, "the count");
        check(file_is(data, size), "the file stays");
        vault_lock();
    }
    fflush(stdout);
    return 0;
}

static int changed_outside(void)
{
    random_list(&wanted, 3);
    save_new(&wanted);
    put("something else, and longer than 24", 34);
    check(vault_add(&wanted.of[0]) == VAULT_CHANGED_OUTSIDE, "not saved");
    check(is_vault(&wanted), "the vault is as before");
    check(file_is("something else, and longer than 24", 34), "it stays");
    vault_lock();
    fflush(stdout);
    return 0;
}

/* ---- what stays in the memory ---- */

extern char __data_start[], _end[];

/* In all of the program's variables, also those private to vault.c */
__attribute__((no_sanitize("address", "undefined")))
static int copies_of(const char *secret)
{
    int copies = 0;

    for (const char *at = __data_start; at + 20 < _end; at++) {
        int same = 0;
        while (same < 20 && at[same] == secret[same])
            same++;
        copies += same == 20;
    }
    return copies;
}

static int nothing_stays(void)
{
    char secret[FIELD_SIZE];            /* not a constant of the program's */
    struct vault_entry entry = { "Bank", "me", "" };

    for (int i = 0; i < 20; i++)
        secret[i] = 'a' + (i * 7 + 3) % 26;
    secret[20] = '\0';
    strcpy(entry.password, secret);
    vault_look();
    vault_create(secret);
    vault_add(&entry);
    vault_replace(0, &entry);
    vault_lock();
    vault_open(secret);
    check(vault.count == 1, "opened");
    check(copies_of(secret) == 2, "the entry and the master password");
    vault_open("wrong");
    vault_lock();
    check(copies_of(secret) == 0, "nothing is left");
    check(!vault_has_password(secret), "the password is gone");
    fflush(stdout);
    return 0;
}

int main(void)
{
    counts = mmap(NULL, sizeof(*counts), PROT_READ | PROT_WRITE,
                  MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    card_make();
    card_copy(empty_card);
    for (int count = 0; count <= MOST_ENTRIES; count++)
        run(old_to_new, "old to new", count);
    for (int count = 0; count < MOST_TO_ADD; count += count < 5 ? 1 : 11)
        run(new_to_old, "new to old", count);
    run(new_to_old, "new to old", MOST_TO_ADD);
    run(empty_titles, "empty titles", 0);
    try_changes();
    run(cut_files, "a file cut off", 0);
    run(random_files, "random bytes", 0);
    run(changed_outside, "changed by a computer", 0);
    run(nothing_stays, "locked", 0);
    printf("vault: %ld checks, %ld failed\n", counts->tried,
           counts->failures);
    return counts->failures != 0;
}
