/* SPDX-License-Identifier: GPL-2.0-or-later */
/* One app's file, from stores/: whenever the power goes or the card fails, the
 * next start finds what was saved before or what was saved last, never the
 * defaults. */
#include "stores/store.h"
#include "../ui/ui_saved.h"

/* The app adds 1 to its number each time. With its defaults it would get to 1. */
enum { BEFORE = 5, LAST, SAVED = 10, NOT_SAVED };

static unsigned char before[CARD_IMAGE];
static long checks, failures, when;
static int length;                      /* so many calls fail */
static bool fails_until_saved;          /* else only while it is loaded */

static void check(bool is_good, const char *wanted)
{
    checks++;
    if (!is_good && failures++ < 10)
        printf("FAILED: %s: %s, at %ld, %d calls\n", store_name, wanted, when,
               length);
}

static int set_up(void)
{
    store_load();
    store_set(BEFORE);
    store_save();
    store_load();
    return store_number();
}

static int change(void)
{
    bool is_saved;

    if (length)
        failing_calls = (struct calls){ calls + when, calls + when + length };
    store_load();
    if (!fails_until_saved)
        failing_calls = (struct calls){ 0, 0 };
    store_set(store_number() + 1);
    is_saved = store_save();
    return is_saved ? SAVED : NOT_SAVED;
}

static int start(void)
{
    store_load();
    return store_number();
}

static void check_start(int result)
{
    int found = in_child(start, -1, NULL);

    check(found == LAST || (found == BEFORE && result != SAVED),
          result == SAVED ? "saved, but it isn't there" : "it is lost");
    check(!card_problem(), "the card");
}

static void try_cuts(void)
{
    long writes = 0;

    length = 0, when = 0;
    in_child(change, -1, &writes);
    check(in_child(start, -1, NULL) == LAST, "it is saved");
    for (when = 0; when < writes && !store_is_settings; when++) {
        card_put_back(before);
        in_child(change, when, NULL);
        check_start(NOT_SAVED);
    }
}

static void try_failures(void)
{
    static const int lengths[] = { 1, 2, 5, 20, 100000 };

    for (unsigned i = 0; i < ARRAYLEN(lengths); i++)
        for (when = 0; when < 120; when++) {
            length = lengths[i];
            card_put_back(before);
            check_start(in_child(change, -1, NULL));
        }
}

/* What a version left that saved as a copy, then removed the file and
 * renamed the copy */
static void write_text(const char *path, const char *text)
{
    int file = open(path, O_WRONLY | O_CREAT | O_TRUNC);

    write(file, text, strlen(text));
    close(file);
}

static bool has_text(const char *path, const char *text)
{
    char found[8] = "";
    int file = open(path, O_RDONLY);

    if (file < 0)
        return false;
    read(file, found, sizeof(found) - 1);
    close(file);
    return !strcmp(found, text);
}

static int take_over(void)
{
    write_text("/lost.tmp", "whole");
    write_text("/kept", "old");
    write_text("/kept.tmp", "part");
    ui_saved_take_over("/lost", ".tmp");
    ui_saved_take_over("/kept", ".tmp");
    return has_text("/lost", "whole") && !file_exists("/lost.tmp") &&
           has_text("/kept", "old") && !file_exists("/kept.tmp");
}

int main(void)
{
    card_make();
    check(in_child(set_up, -1, NULL) == BEFORE, "set up");
    card_copy(before);
    try_cuts();
    try_failures();
    fails_until_saved = true;
    if (!store_is_settings)
        try_failures();
    check(in_child(take_over, -1, NULL) == 1, "an old copy is taken over");
    printf("%s: %ld checks, %ld failed\n", store_name, checks, failures);
    return failures != 0;
}
