/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the Reader saves, on a card that fails for a moment or loses its power:
 * the place in a book, and the list of the last books. */
#include "player.h"
#include "../../reader/reader_storage.h"
#undef READER_DATA_DIR
#define READER_DATA_DIR ""              /* the card's root is its only folder */
#define LCD_WIDTH 128
#include "../../reader/reader_storage.c"

#define PLACE_FILE "/place.pos"

static long failures, tried;
static const char *what;
static long when;
static int length;                      /* so many calls fail */

static void check(bool is_good, const char *wanted)
{
    tried++;
    if (is_good || failures++ >= 20)
        return;
    printf("FAILED: %s: %s, at %ld, %d calls\n", what, wanted, when, length);
}

int fonts_family_count(void) { return FONTS_FIXED + 1; }

/* ---- the step under test ---- */

enum { FINE, NOT_SAVED, OLD, BOOKS_LOST = 20, BOOK_TWICE, NOT_AGAIN, PLACE_LOST };

static int books_before;                /* 1 to n: book n was read last */
static int book_read;                   /* the step: this one is read... */
static bool is_removed;                 /* ...or taken off the list */

static const char *path_of(int book)
{
    static char path[32];

    snprintf(path, sizeof(path), "/Books/%d.epub", book);
    return path;
}

static bool read_book(int book, int progress)
{
    struct recent_book room[2];
    struct { int32_t book, progress; } place = { book, progress };
    bool is_saved = storage_save(PLACE_FILE, &place, sizeof(place));

    return recent_add(path_of(book), "A title", progress, room) && is_saved;
}

static int set_up(void)
{
    for (int book = 1; book <= books_before; book++)
        if (!read_book(book, book))
            return NOT_SAVED;
    return FINE;
}

static bool do_step(void)
{
    struct recent_book room;

    return is_removed ? recent_remove(path_of(book_read), &room) : read_book(book_read, 500);
}

static int step(void)
{
    if (length)
        failing_calls = (struct calls){ calls + when, calls + when + length };
    return do_step() ? FINE : NOT_SAVED;
}

/* ---- what is there after it ---- */

/* Every other book once, in their order; the one of the step may be where it
 * was, where it goes, or gone if that was the step. */
static int look(void)
{
    struct { int32_t book, progress; } place;
    int last = books_before + 1, seen = 0, others = 0, count = recent_count();
    int kept = MIN(books_before, RECENT_BOOKS);
    bool was_there = book_read <= books_before && book_read > books_before - kept;
    bool is_first = false;
    struct recent_book found;

    for (int i = 0; i < count; i++)
    {
        int book = 0;

        if (!recent_get(i, &found) || sscanf(found.path, "/Books/%d.epub", &book) != 1
            || strcmp(found.title, "A title"))
            return BOOKS_LOST;
        if (book == book_read)
        {
            is_first |= i == 0;
            if (++seen > 1)
                return BOOK_TWICE;
            continue;
        }
        if (book >= last)
            return BOOKS_LOST;
        last = book;
        others++;
    }
    if (others < kept - was_there - (is_first && !was_there && kept == RECENT_BOOKS))
        return BOOKS_LOST;
    if (!seen && was_there && !is_removed)
        return BOOKS_LOST;
    if (!storage_load(PLACE_FILE, &place, sizeof(place)))
        return books_before ? PLACE_LOST : OLD;
    if (is_removed)
        return seen ? OLD : FINE;
    if (place.book != books_before && place.book != book_read)
        return PLACE_LOST;
    return is_first && place.progress == 500 ? FINE : OLD;
}

/* The card is well again and the Reader goes on */
static int step_and_go_on(void)
{
    int result = step(), found;

    failing_calls = (struct calls){ 0, 0 };
    found = look();
    if (found != FINE && found != OLD)
        return found;
    if (result == FINE && found == OLD)
        return BOOKS_LOST;
    if (!do_step() || look() != FINE)
        return NOT_AGAIN;
    return FINE;
}

/* ---- settings ---- */

static bool has_older_settings;         /* a file of before the display's one */

static int save_older_settings(void)
{
    size_t size = has_older_settings ? offsetof(struct reader_settings, display_goes_off)
                                     : sizeof(reader_settings);

    reader_settings_load();
    reader_settings.words_a_minute = 300;
    return storage_write(SETTINGS_FILE, &reader_settings, size) ? FINE : NOT_SAVED;
}

static int change_settings(void)
{
    reader_settings_load();
    reader_settings.words_a_minute = 400;
    reader_settings.display_goes_off = true;
    reader_settings_save();
    return FINE;
}

static int look_at_settings(void)
{
    reader_settings_load();
    if (reader_settings.words_a_minute == 300 && !reader_settings.display_goes_off)
        return OLD;
    return reader_settings.words_a_minute == 400 && reader_settings.display_goes_off
        ? FINE : PLACE_LOST;
}

static unsigned char before[CARD_IMAGE], empty_card[CARD_IMAGE];

static void try_step(const char *name, int books, int book, bool remove_it)
{
    static const int lengths[] = { 1, 3, 8, 30, 100000 };
    long writes = 0;
    int found;

    what = name, books_before = books, book_read = book, is_removed = remove_it;
    length = 0, when = 0;
    card_put_back(empty_card);
    check(in_child(set_up, -1, NULL) == FINE, "the books before");
    card_copy(before);
    check(in_child(step, -1, &writes) == FINE, "it is saved");
    check(in_child(look, -1, NULL) == FINE, "it is there");
    for (when = 0; when < writes; when++)
    {
        card_put_back(before);
        in_child(step, when, NULL);
        found = in_child(look, -1, NULL);
        check(found == FINE || found == OLD, "after a power cut");
        check(!card_problem(), "the card after a power cut");
    }
    for (unsigned i = 0; i < ARRAYLEN(lengths); i++)
        for (when = 0; when < 300; when++)
        {
            length = lengths[i];
            card_put_back(before);
            found = in_child(step_and_go_on, -1, NULL);
            check(found != BOOKS_LOST, "books are lost");
            check(found != NOT_AGAIN, "it can't be saved again");
            check(found == FINE || found == BOOKS_LOST || found == NOT_AGAIN, "something else");
        }
}

static void try_settings(const char *name, bool older)
{
    long writes = 0;
    int found;

    what = name, has_older_settings = older;
    length = 0, when = 0;
    card_put_back(empty_card);
    check(in_child(save_older_settings, -1, NULL) == FINE, "the settings before");
    check(in_child(look_at_settings, -1, NULL) == OLD, "they are read");
    card_copy(before);
    in_child(change_settings, -1, &writes);
    check(in_child(look_at_settings, -1, NULL) == FINE, "the new ones are there");
    for (when = 0; when < writes; when++)
    {
        card_put_back(before);
        in_child(change_settings, when, NULL);
        found = in_child(look_at_settings, -1, NULL);
        check(found == FINE || found == OLD, "after a power cut");
        check(!card_problem(), "the card after a power cut");
    }
}

int main(void)
{
    card_make();
    card_copy(empty_card);
    try_step("the first book", 0, 1, false);
    try_step("a new book", 5, 6, false);
    try_step("a new book, the list is full", 14, 15, false);
    try_step("the last book again", 5, 5, false);
    try_step("an older book", 8, 3, false);
    try_step("off the list", 8, 3, true);
    try_step("the only one off the list", 1, 1, true);
    try_settings("settings", false);
    try_settings("settings of an older Reader", true);
    printf("%ld checks of what the Reader saves, %ld failed\n", tried, failures);
    return failures != 0;
}
