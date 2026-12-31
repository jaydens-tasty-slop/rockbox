/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The file of the shortcuts, when one is added: a cut at any write, a full
 * card or one that fails for a moment leaves the old file or the new one. */
#include "screens.h"
#include "../../shortcuts/shortcuts_common.c"
#include "../../shortcuts/shortcuts_append.c"

#define ADDED "/Music.mp3"

enum { NEITHER, OLD, NEW, NO_FILE };

static long failures, tried;
static const char *what;
static long when;
static int length, entries;
static unsigned char before[CARD_IMAGE], empty_card[CARD_IMAGE];
static char old_text[20000], new_text[20100];

static void check(bool is_good, const char *wanted)
{
    tried++;
    if (is_good || failures++ >= 20)
        return;
    printf("FAILED: %s: %s, at %ld, %d calls, %d entries\n", what, wanted,
           when, length, entries);
}

static void make_texts(void)
{
    strcpy(old_text, "#Display last path segments=2\n");
    for (int i = 0; i < entries; i++)
        sprintf(old_text + strlen(old_text), i % 2 ? "/Folder %d/\tShown\n"
                                                   : "/A song %d.mp3\n", i);
    snprintf(new_text, sizeof(new_text), "%s" ADDED "\n", old_text);
}

static void put(const char *path, const char *text)
{
    int file = open(path, O_WRONLY | O_CREAT | O_TRUNC);

    write(file, text, strlen(text));
    close(file);
}

static int set_up(void)
{
    put(SHORTCUTS_FILENAME, old_text);
    put(ADDED, "x");
    return OLD;
}

static int look_at_file(void)
{
    static char found[21000];
    int file, size;

    set_inputs(NULL);
    allocate_memory(&memory_buf, &memory_bufsize);
    load_sc_file(&sc_file, SHORTCUTS_FILENAME, true, memory_buf,
                 memory_bufsize);
    if (file_exists(SHORTCUTS_FILENAME UI_FILE_UNFINISHED))
        return NEITHER;
    file = open(SHORTCUTS_FILENAME, O_RDONLY);
    if (file < 0)
        return NO_FILE;
    size = read(file, found, sizeof(found));
    close(file);
    return size == (int)strlen(old_text) && !memcmp(found, old_text, size) ? OLD
         : size == (int)strlen(new_text) && !memcmp(found, new_text, size) ? NEW
         : NEITHER;
}

static int add(void)
{
    set_inputs(NULL);
    if (length)
        failing_calls = (struct calls){ calls + when, calls + when + length };
    return plugin_start(ADDED) == PLUGIN_OK ? NEW : OLD;
}

static void try_file(void)
{
    static const int lengths[] = { 1, 3, 8, 30, 100000 };
    int result, found, olds = 0, news = 0;
    long writes;

    make_texts();
    length = 0, when = 0;
    what = "a file";
    card_put_back(empty_card);
    in_child(set_up, -1, NULL);
    card_copy(before);
    check(in_child(look_at_file, -1, NULL) == OLD, "it is read");
    check(in_child(add, -1, &writes) == NEW, "it is saved");
    check(in_child(look_at_file, -1, NULL) == NEW, "the new one is read");

    what = "a cut";
    for (when = 0; when < writes; when++) {
        card_put_back(before);
        in_child(add, when, NULL);
        found = in_child(look_at_file, -1, NULL);
        check(found == OLD || found == NEW, "the old or the new file");
        check(!card_problem(), "the card");
        olds += found == OLD, news += found == NEW;
    }

    what = "a call fails";
    for (unsigned i = 0; i < ARRAYLEN(lengths); i++)
        for (when = 0; when < 150; when++) {
            length = lengths[i];
            card_put_back(before);
            result = in_child(add, -1, NULL);
            found = in_child(look_at_file, -1, NULL);
            check(result == NEW ? found == NEW : found == OLD || found == NEW,
                  "what it said");
        }
    length = 0;

    what = "a full card";
    for (when = 0; when < 20; when++) {
        card_put_back(before);
        card_fill(when);
        result = in_child(add, -1, NULL);
        found = in_child(look_at_file, -1, NULL);
        check(result == NEW ? found == NEW : found == OLD, "what it said");
    }
    printf("%d entries: %ld cuts, %d old, %d new\n", entries, writes, olds,
           news);
}

int main(void)
{
    static const int sizes[] = { 0, 1, 60 };

    card_make();
    card_copy(empty_card);
    for (unsigned i = 0; i < ARRAYLEN(sizes); i++) {
        entries = sizes[i];
        try_file();
    }
    printf("shortcuts: %ld checks, %ld failed\n", tried, failures);
    return failures != 0;
}
