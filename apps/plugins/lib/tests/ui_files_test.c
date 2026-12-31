/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Saves a file on the core's own FAT code and stops it in every way: whatever
 * happens, the next start has to find the old file or the new one. Without an
 * argument a few cases with every cut, and then a number of random ones, always
 * the same; arguments: random ones for so many seconds, and with which seed,
 * else one that is printed. */
#include <time.h>
#include <unistd.h>
#include "plugin.h"
#include "card.h"
#include "player.h"
#include "lib/ui/ui_files.h"

#define FILE_NAME "/a longer name.dat"
#define COPY_NAME FILE_NAME UI_FILE_UNFINISHED
#define OTHER_NAME "/other.dat"
#define OTHER_SIZE 3000
#define MOST 20000
#define MISSING (-1)
#define LAYOUTS 12

static const int sizes[] = { MISSING, 0, 1, 100, 511, 512, 513, 1024, 1025,
                             5000, MOST };

/* ---- what is tried ---- */

static struct scene {
    int old_size, new_size;
    int layout;                 /* more of it: more files beside it */
    bool in_pieces;
} scene;

static char old_text[MOST], new_text[MOST];
static const char *what;        /* is done to it, */
static long when;               /* and at which write or call */
static long failures, tried, cut_by_core;

static void check(bool is_good, const char *wanted, int found)
{
    if (is_good)
        return;
    if (failures++ < 20)
        printf("FAILED: %s, not %d: from %d to %d bytes, layout %d%s, %s %ld\n",
               wanted, found, scene.old_size, scene.new_size, scene.layout,
               scene.in_pieces ? ", in pieces" : "", what, when);
}

/* ---- steps, each in a process of its own: a start of the player ---- */

enum status { DONE, NOT_DONE, HALF_DONE, TOO_MANY_OPEN, OLD = 20, NEW,
              NEITHER, COPY_LEFT, OTHER_LOST, NEIGHBOUR_LOST,
              NOT_SAVED_LATER };

static void put(const char *path, const char *text, int size)
{
    int file = open(path, O_WRONLY | O_CREAT | O_TRUNC);

    write(file, text, size);
    close(file);
}

static int size_of(const char *path, char text[MOST + 1])
{
    int file = open(path, O_RDONLY), size;

    if (file < 0)
        return MISSING;
    size = read(file, text, MOST + 1);
    close(file);
    return size;
}

/* Files, some of them gone again: their folder entries and space are free */
static const char *neighbour(int i)
{
    static char path[20];

    snprintf(path, sizeof(path), "/f%d.dat", i);
    return path;
}

static int next_gone(int i)
{
    return i + 1 + (i + scene.layout) % 3;
}

static int set_up(void)
{
    for (int i = 0; i < 2 * scene.layout; i++)
        put(neighbour(i), old_text, 100 + i);
    if (scene.old_size != MISSING)
        put(FILE_NAME, old_text, scene.old_size);
    for (int i = 0; i < 2 * scene.layout; i = next_gone(i))
        remove(neighbour(i));
    return DONE;
}

static bool are_neighbours_whole(void)
{
    static char text[MOST + 1];
    int gone = 0;

    for (int i = 0; i < 2 * scene.layout; i++) {
        int size = i == gone ? MISSING : 100 + i;

        if (size_of(neighbour(i), text) != size ||
            (size != MISSING && memcmp(text, old_text, size)))
            return false;
        if (i == gone)
            gone = next_gone(i);
    }
    return true;
}

static enum ui_file_result save(const char *text, int size)
{
    if (!scene.in_pieces)
        return ui_file_save(FILE_NAME, text, size);
    if (!ui_file_begin(FILE_NAME))
        return UI_FILE_NOT_SAVED;
    for (int i = 0; i < size; i += 700)
        ui_file_write(text + i, MIN(700, size - i));
    return ui_file_finish(true);
}

static int save_new(void)
{
    enum ui_file_result result = save(new_text, scene.new_size);

    if (open_files || most_open > 2)
        return TOO_MANY_OPEN;
    return result == UI_FILE_SAVED ? DONE
         : result == UI_FILE_NOT_SAVED ? NOT_DONE : HALF_DONE;
}

static int recover(void)
{
    return ui_file_recover(FILE_NAME) ? DONE : NOT_DONE;
}

/* Takes space that the file or its copy may still need */
static int make_other(void)
{
    static char text[OTHER_SIZE];

    memset(text, 'z', sizeof(text));
    put(OTHER_NAME, text, sizeof(text));
    return DONE;
}

static enum status look(void)
{
    static char text[MOST + 1];
    int size = size_of(FILE_NAME, text);

    if (size == scene.new_size && !memcmp(text, new_text, size))
        return NEW;
    if (size == scene.old_size &&
        (size == MISSING || !memcmp(text, old_text, size)))
        return OLD;
    /* an empty one may be gone */
    if (size == MISSING && (scene.old_size == 0 || scene.new_size == 0))
        return scene.old_size == 0 ? OLD : NEW;
    return NEITHER;
}

static bool is_other_lost(void)
{
    static char text[MOST + 1];
    int size = size_of(OTHER_NAME, text);

    for (int i = 0; i < size; i++)
        if (text[i] != 'z')
            return true;
    return size != MISSING && size != OTHER_SIZE;
}

static void heal(void)
{
    failing_calls = bad_writes = card_failing_reads = card_failing_writes =
        (struct calls){ 0, 0 };
    card_bad_sector = -1;
    files_left = 100;
}

static int start(void)
{
    enum status found;

    heal();
    if (!ui_file_recover(FILE_NAME))
        return NOT_DONE;
    found = look();
    if (found != NEITHER && file_exists(COPY_NAME))
        return COPY_LEFT;
    if (!are_neighbours_whole())
        return NEIGHBOUR_LOST;
    return is_other_lost() ? OTHER_LOST : found;
}

static int start_and_save(void)
{
    enum status found = start();

    if (found != OLD && found != NEW)
        return found;
    return save(old_text, 900) == UI_FILE_SAVED &&
           save(new_text, scene.new_size) == UI_FILE_SAVED &&
           look() == NEW ? found : NOT_SAVED_LATER;
}

/* ---- a power cut ---- */

static unsigned char empty_card[CARD_IMAGE], before[CARD_IMAGE],
                     after_cut[CARD_IMAGE];

static void prepare(struct scene wanted)
{
    scene = wanted;
    if (scene.old_size == 0 && scene.new_size == 0)
        scene.new_size = 1;             /* else it isn't known which it is */
    what = "at the start", when = 0;
    card_put_back(empty_card);
    check(in_child(set_up, -1, NULL) == DONE, "files", 0);
    card_copy(before);
}

static void check_card(void)
{
    const char *problem = card_problem();

    tried++;
    check(!problem, problem, 0);
}

static void check_start(void)
{
    int status = in_child(start_and_save, -1, NULL);

    check(status == OLD || status == NEW, "the old or the new file", status);
    check_card();
}

/* The core links a folder's new cluster before clearing it. A cut between the
 * two damages the folder whoever makes the file: no fault of the save. */
static bool was_folder_cut(const unsigned char image[CARD_IMAGE])
{
    if (!card_folder_was_cut(image))
        return false;
    cut_by_core++;
    return true;
}

static void take_space(void)
{
    if (card_chain_was_cut())
        cut_by_core++;
    else
        in_child(make_other, -1, NULL);
}

/* The power goes again after the cut at `when`, while the save is completed,
 * or while something saves without having done that */
static void try_second_cuts(int (*step)(void), const char *name)
{
    long writes;

    what = name;
    in_child(step, -1, &writes);
    for (long i = 0; i < 2 * writes; i++) {
        card_put_back(after_cut);
        in_child(step, i / 2, NULL);
        if (was_folder_cut(after_cut))
            continue;
        if (i % 2)
            take_space();
        check_start();
    }
    what = "cut at";
}

static bool cut_save(long at)
{
    int status;

    card_put_back(before);
    status = in_child(save_new, at, NULL);
    check(status == CARD_CUT, "a cut", status);
    return !was_folder_cut(before);
}

/* A save that is given up leaves a copy without a seal, if it is cut off */
static int give_up(void)
{
    if (!ui_file_begin(FILE_NAME))
        return NOT_DONE;
    ui_file_write(new_text, scene.new_size);
    ui_file_finish(false);
    return DONE;
}

static void try_given_up(void)
{
    long writes = 0;

    card_put_back(before);
    in_child(give_up, -1, &writes);
    for (when = 0; when < writes; when++) {
        card_put_back(before);
        in_child(give_up, when, NULL);
        if (was_folder_cut(before))
            continue;
        card_copy(after_cut);
        try_second_cuts(save_new, "save cut after giving up was cut at");
        try_second_cuts(give_up, "given up again after that was cut at");
    }
}

/* A copy with a seal, but not what was written: a card can do that */
static int damage_copy(void)
{
    int file = open(COPY_NAME, O_RDWR);
    char c;

    if (file < 0 || scene.new_size <= 0)
        return NOT_DONE;
    read(file, &c, 1);
    c ^= 1;
    lseek(file, 0, SEEK_SET);
    write(file, &c, 1);
    close(file);
    return look() == OLD ? DONE : NOT_DONE;
}

static void try_damaged_copy(void)
{
    int status;

    card_put_back(after_cut);
    if (in_child(damage_copy, -1, NULL) != DONE)
        return;
    status = in_child(start, -1, NULL);
    check(status == OLD, "the old file, not a damaged copy", status);
}

static void try_cut(long at)
{
    int status;

    what = "cut at", when = at;
    for (int with_other = 0; with_other < 2; with_other++) {
        if (!cut_save(at))
            return;
        if (with_other)
            take_space();
        card_copy(after_cut);
        status = in_child(recover, -1, NULL);
        check(status == DONE, "recovered", status);
        check_start();
        if (at % 4 == with_other)
            try_second_cuts(recover, "recovery cut after the cut at");
        if (scene.in_pieces && at % 4 == with_other)
            try_second_cuts(save_new, "next save cut after the cut at");
    }
    try_damaged_copy();
}

/* Then the file is changed on a computer: that must stay if its size tells */
static int edit(void)
{
    int size = MAX(scene.old_size, scene.new_size) + 1;
    static char text[MOST + 1], found[MOST + 1];

    memset(text, 'e', sizeof(text));
    put(FILE_NAME, text, size);
    if (!ui_file_recover(FILE_NAME) || file_exists(COPY_NAME))
        return NOT_DONE;
    return size_of(FILE_NAME, found) == size && !memcmp(text, found, size)
           ? DONE : NEITHER;
}

static long count_writes(void)
{
    long writes = 0;
    int status;

    card_put_back(before);
    status = in_child(save_new, -1, &writes);
    check(status == DONE, "saved", status);
    check(card_fats_are_same(), "two tables that are the same", 0);
    check_card();
    return writes;
}

static void try_cuts(void)
{
    long writes = count_writes();

    for (long i = 0; i < writes; i++)
        try_cut(i);
}

static void try_edits(void)
{
    long writes = count_writes();

    for (long i = 0; i < writes; i++) {
        what = "edited after a cut at", when = i;
        if (!cut_save(i))
            continue;
        int status = in_child(edit, -1, NULL);
        check(status == DONE, "the edited file", status);
        check_card();
    }
}

/* ---- a card that fails, or is full, and too few files ---- */

/* What it says must be so */
static int save_and_look(void)
{
    int result = save_new();

    heal();
    if (result == DONE)
        return look() == NEW ? DONE : NEITHER;
    /* the empty file that a new one starts as goes with its copy */
    if (result == NOT_DONE)
        return look() == OLD || file_exists(COPY_NAME) ? NOT_DONE : NEITHER;
    return result == HALF_DONE && look() == NEITHER && !file_exists(COPY_NAME)
           ? NEITHER : result;
}

static int look_for_copy(void)
{
    return ui_file_is_half_saved(FILE_NAME) ? COPY_LEFT : DONE;
}

/* Reading and writing fail: then the copy may not be on the card either */
static bool may_lose_copy(void)
{
    return card_failing_writes.to > 0 || card_failing_reads.to > 0;
}

static int try_save(void)
{
    int status, later;
    bool has_copy;

    card_put_back(before);
    status = in_child(save_and_look, -1, NULL);
    check(status == DONE || status == NOT_DONE || status == HALF_DONE ||
          status == CARD_PANIC, "what it said", status);
    if (status == CARD_PANIC && was_folder_cut(before))
        return status;
    has_copy = in_child(look_for_copy, -1, NULL) == COPY_LEFT;
    later = in_child(start, -1, NULL);
    check((later == NEW && status != NOT_DONE) ||
          (later == OLD && status != DONE &&
           (status == NOT_DONE || (may_lose_copy() && !has_copy))),
          "the file that it said", later);
    check_card();
    return status;
}

static void try_failures(struct calls *failing, const char *name)
{
    static const int counts[] = { 1, 2, 3, 8, 1000000 };

    what = name;
    for (when = 0; when < 70; when++)
        for (unsigned i = 0; i < ARRAYLEN(counts); i++) {
            *failing = (struct calls){ when, when + counts[i] };
            check(try_save() != HALF_DONE || counts[i] > 1 ||
                  failing != &failing_calls, "a second try", HALF_DONE);
        }
    *failing = (struct calls){ 0, 0 };
}

/* The card fails for a moment while a save that was cut off is completed, and
 * the app goes on: what it may read is whole, and the copy isn't lost */
static int recover_and_save(void)
{
    struct calls calls_then = failing_calls, reads_then = card_failing_reads;
    bool can_read = ui_file_recover(FILE_NAME), is_whole;

    heal();
    is_whole = look() != NEITHER;
    if (can_read && !is_whole)
        return NEITHER;
    failing_calls = calls_then, card_failing_reads = reads_then;
    return save(new_text, scene.new_size) == UI_FILE_SAVED ? DONE : NOT_DONE;
}

static void try_failing_recovery(struct calls *failing, const char *name,
                                 long most)
{
    static const int counts[] = { 1, 2, 4, 9 };
    int status;

    what = name;
    for (when = 0; when < most; when++)
        for (unsigned i = when % 2; i < ARRAYLEN(counts); i += 2) {
            card_put_back(after_cut);
            *failing = (struct calls){ when, when + counts[i] };
            status = in_child(recover_and_save, -1, NULL);
            *failing = (struct calls){ 0, 0 };
            check(status != NEITHER, "a file that can be read", status);
            check_start();
        }
}

static void try_failing_recoveries(int step)
{
    long writes = count_writes();

    for (long i = rand() % step; i < writes; i += step) {
        if (!cut_save(i))
            continue;
        card_copy(after_cut);
        try_failing_recovery(&failing_calls, "calls fail after a cut, from",
                             40);
        try_failing_recovery(&card_failing_reads,
                             "reads fail after a cut, from", 12);
    }
}

static void try_few_files(void)
{
    what = "files that can be opened:";
    for (when = 0; when < 4; when++) {
        files_left = when;
        try_save();
        files_left = 100;
        if (when >= 2)
            check(in_child(start, -1, NULL) == NEW, "saved with two files", 0);
    }
}

/* No room for the file, and one call fails too: when it says that the old one
 * stays it does so also later, with more room */
static int set_up_big_file(void)
{
    set_up();
    put(OTHER_NAME, new_text, 8000);
    return DONE;
}

static int make_room(void)
{
    return remove(OTHER_NAME) == 0 ? DONE : NOT_DONE;
}

static void try_full_and_failing(void)
{
    int status, later;

    prepare((struct scene){ 100, 5000, 1, false });
    card_put_back(empty_card);
    in_child(set_up_big_file, -1, NULL);
    card_fill(12);                      /* enough for the copy only */
    card_copy(before);
    what = "full, and one call fails:";
    for (when = 0; when < 120; when++) {
        card_put_back(before);
        failing_calls = (struct calls){ when, when + 1 };
        status = in_child(save_new, -1, NULL);
        failing_calls = (struct calls){ 0, 0 };
        in_child(make_room, -1, NULL);
        later = in_child(start, -1, NULL);
        check(status == NOT_DONE ? later == OLD
              : status == HALF_DONE && (later == OLD || later == NEW),
              "the file that it said", later);
    }
}

/* A folder with a fault behind the file never tells that no copy is there.
 * What is in the file must still be seen, and nothing is written. */
static int start_in_bad_folder(void)
{
    if (ui_file_try_recover(FILE_NAME) != UI_FILE_UNSURE || look() != OLD ||
        ui_file_recover(FILE_NAME))
        return NEITHER;
    return save(new_text, scene.new_size) == UI_FILE_NOT_SAVED &&
           card_writes == 0 && look() == OLD ? DONE : NOT_DONE;
}

static int set_up_long_folder(void)
{
    put(FILE_NAME, old_text, scene.old_size);
    for (int i = 0; i < 40; i++)
        put(neighbour(i), old_text, 10);
    return DONE;
}

static void try_bad_folder(void)
{
    prepare((struct scene){ 5000, 6000, 1, false });
    card_put_back(empty_card);
    in_child(set_up_long_folder, -1, NULL);
    what = "a folder with a bad sector", when = 0;
    card_bad_sector = card_last_folder_sector();
    check(in_child(start_in_bad_folder, -1, NULL) == DONE, "the old file", 0);
    card_bad_sector = -1;
    what = "a folder that loops";
    card_loop_folder();
    check(in_child(start_in_bad_folder, -1, NULL) == DONE, "the old file", 0);
}

/* The start after a cut on a card with a sector that has gone bad, but in no
 * folder: a file that is half written is never shown */
static int start_with_bad_sector(void)
{
    enum ui_file_recovery recovery = ui_file_try_recover(FILE_NAME);

    heal();
    return recovery != UI_FILE_INCOMPLETE && look() == NEITHER ? NEITHER
                                                               : DONE;
}

static void try_bad_sectors(void)
{
    long writes;

    prepare((struct scene){ 1500, 2600, 1, false });
    writes = count_writes();
    what = "bad sector:";
    for (long i = 0; i < writes; i++) {
        if (!cut_save(i))
            continue;
        card_copy(after_cut);
        for (when = 1; when < 24; when++) {
            card_put_back(after_cut);
            card_bad_sector = CARD_FIRST_DATA + when;
            check(in_child(start_with_bad_sector, -1, NULL) == DONE,
                  "a whole file or none", i);
            card_bad_sector = -1;
        }
    }
}

/* The start after each cut must do without more room */
static void try_cuts_when_full(int free_clusters)
{
    long writes = 0;
    int status;

    card_put_back(before);
    in_child(save_new, -1, &writes);
    what = "cut, free clusters:", when = free_clusters;
    for (long i = 0; i < writes; i++) {
        if (!cut_save(i))
            continue;
        status = in_child(start, -1, NULL);
        check(status == OLD || status == NEW, "the old or the new file",
              status);
        check_card();
    }
}

static void try_full_card(void)
{
    for (int i = 0; i < 14; i++) {
        what = "free clusters:", when = i;
        card_put_back(empty_card);
        in_child(set_up, -1, NULL);
        card_fill(i);
        card_copy(before);
        try_save();
        try_cuts_when_full(i);
    }
}

/* ---- all of it ---- */

static void try_some(void)
{
    static const struct scene cuts[] = {
        { MISSING, 1025, 0, false }, { 100, 513, 1, true },
        { 1025, 100, 3, false }, { 512, 512, 2, true },
        { MISSING, 100, 3, false },
    };

    /* an empty file that has to be empty again when there is no room */
    prepare((struct scene){ 0, 513, 1, false });
    try_full_card();
    for (unsigned i = 0; i < ARRAYLEN(cuts); i++) {
        prepare(cuts[i]);
        try_cuts();
        try_few_files();
        try_full_card();
        try_edits();
    }
    try_given_up();
    prepare(cuts[1]);
    try_failures(&failing_calls, "failing call");
    try_failures(&bad_writes, "bad write");
    try_failing_recoveries(3);
    /* the empty start of a new file goes with its copy, or neither does */
    prepare((struct scene){ MISSING, 511, 5, true });
    try_failing_recoveries(2);
    try_full_and_failing();
    try_bad_folder();
    try_bad_sectors();
}

static void try_random(void)
{
    prepare((struct scene){ sizes[rand() % ARRAYLEN(sizes)],
                            sizes[1 + rand() % (ARRAYLEN(sizes) - 1)],
                            rand() % LAYOUTS, rand() % 2 });
    try_few_files();
    switch (rand() % 10) {
    case 0: try_failures(&failing_calls, "failing call"); break;
    case 1: try_failures(&card_failing_writes, "failing write"); break;
    case 2: try_failures(&card_failing_reads, "failing read"); break;
    case 3: try_full_card(); break;
    case 4: try_edits(); break;
    case 5: try_failures(&bad_writes, "bad write"); break;
    case 6: try_given_up(); break;
    case 7: try_failing_recoveries(5); break;
    default: try_cuts();
    }
}

#define USUAL_SEED 1
#define USUAL_ROUNDS 30

int main(int count, char **arguments)
{
    int seconds = count > 1 ? atoi(arguments[1]) : 0;
    unsigned seed = count > 2 ? strtoul(arguments[2], NULL, 10)
                  : count > 1 ? (unsigned)time(NULL) ^ (unsigned)getpid()
                              : USUAL_SEED;
    time_t end;

    for (int i = 0; i < MOST; i++) {
        old_text[i] = 'a' + i % 23;
        new_text[i] = 'A' + i % 25;
    }
    card_make();
    card_copy(empty_card);
    if (count == 1)
        try_some();
    srand(seed);
    for (int i = 0; count == 1 && i < USUAL_ROUNDS; i++)
        try_random();
    end = time(NULL) + seconds;
    while (time(NULL) < end && !failures)
        try_random();
    printf("%ld ends, %ld failed; %ld with a fault of the core; seed %u\n",
           tried, failures, cut_by_core, seed);
    return failures != 0;
}
