/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What apps save, as they do it, on a card that fails for a moment or loses
 * its power: nothing of the user's is lost, and the app can save again
 * without a new start. */
#include "player.h"
#include "../../calendarapp/store.h"
#include "../../notes/card.h"
#include "../../notes/pins.h"
#include "../../tabletop/safe_file.h"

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

static void put(const char *path, const char *text)
{
    int file = open(path, O_WRONLY | O_CREAT | O_TRUNC);

    write(file, text, strlen(text));
    close(file);
}

static void fail_from_now(void)
{
    if (length)
        failing_calls = (struct calls){ calls + when, calls + when + length };
}

static void heal(void)
{
    failing_calls = (struct calls){ 0, 0 };
}

/* ---- the calendar: an event moves from one of its files to the other ---- */

#define OTHER_EVENTS 40                 /* in each file */
#define EVENT "Dentist"

enum { SAVED, NOT_SAVED, HALF_SAVED, LOST = 20, TWICE, OTHERS_LOST,
       NOT_AGAIN, NOT_FOUND };

static bool gets_time;                  /* else it loses it */

static void append(char *text, const char *more)
{
    strcat(text, more);
}

static int set_up_calendar(void)
{
    static char memos[8000], events[16000];
    char line[200];

    memos[0] = '\0';
    strcpy(events, "BEGIN:VCALENDAR\r\nVERSION:2.0\r\n");
    for (int i = 0; i < OTHER_EVENTS; i++) {
        if (i == OTHER_EVENTS / 2)
            append(gets_time ? memos : events, gets_time
                   ? "2412202632" EVENT "\n"
                   : "BEGIN:VEVENT\r\nUID:d\r\nDTSTART:20261224T090000\r\n"
                     "SUMMARY:" EVENT "\r\nEND:VEVENT\r\n");
        snprintf(line, sizeof(line), "2512202632Memo %d\n", i);
        append(memos, line);
        snprintf(line, sizeof(line), "BEGIN:VEVENT\r\nUID:%d\r\n"
                 "DTSTART:20261226T100000\r\nSUMMARY:Event %d\r\n"
                 "END:VEVENT\r\n", i, i);
        append(events, line);
    }
    append(events, "END:VCALENDAR\r\n");
    put(MEMO_FILE, memos);
    put(EVENTS_FILE, events);
    return SAVED;
}

static void load(void)
{
    static uint32_t memory[1 << 14];
    static const struct zone zone;
    static bool is_open;

    if (!is_open)
        store_open(memory, sizeof(memory), NO_DAY);
    is_open = true;
    store_start_loading(&zone);
    while (store_load(1))
        ;
}

static int find_event(void)
{
    for (int i = 0; i < store_event_count(); i++) {
        const struct item *item = store_read(i);

        if (item && !strcmp(item->title, EVENT))
            return i;
    }
    return -1;
}

static int move_event(void)
{
    struct item item;
    int event = find_event();

    if (event < 0)
        return NOT_FOUND;
    item = *store_read(event);
    item.start.minute = gets_time ? 9 * 60 : ALL_DAY;
    item.end = (struct moment){ NO_DAY, 0 };
    item.time_basis = TIME_OF_USER;
    fail_from_now();
    return store_change(event, &item);
}

static int load_and_move(void)
{
    load();
    return move_event();
}

/* All the others once, and the event once or twice */
static int look_at_events(void)
{
    int memos = 0, events = 0, wanted = 0;

    for (int i = 0; i < store_event_count(); i++) {
        const struct item *item = store_read(i);
        int number;

        if (!item)
            return OTHERS_LOST;
        if (sscanf(item->title, "Memo %d", &number) == 1)
            memos += number + 1;
        else if (sscanf(item->title, "Event %d", &number) == 1)
            events += number + 1;
        else
            wanted += !strcmp(item->title, EVENT);
    }
    if (memos != OTHER_EVENTS * (OTHER_EVENTS + 1) / 2 || events != memos)
        return OTHERS_LOST;
    return wanted == 0 ? LOST : wanted == 1 ? SAVED : TWICE;
}

static int start_calendar(void)
{
    load();
    return look_at_events();
}

/* The card is well again, and the app goes on as calendar.c does */
static int move_and_go_on(void)
{
    struct item item;
    int result = load_and_move(), found;

    heal();
    if (result == UI_FILE_HALF_SAVED)
        load();
    item_clear(&item);
    strcpy(item.title, "Memo 0");
    item.start.day = FIRST_DAY;
    if (store_add(&item) != UI_FILE_SAVED)
        return NOT_AGAIN;
    for (int i = store_event_count() - 1; i >= 0; i--)
        if (store_read(i)->start.day == FIRST_DAY) {
            if (store_delete(i) != UI_FILE_SAVED)
                return NOT_AGAIN;
            break;
        }
    found = look_at_events();
    if (found != SAVED && found != TWICE)
        return found;
    load();
    return look_at_events();
}

static unsigned char before[CARD_IMAGE], empty_card[CARD_IMAGE];

/* Better twice than lost */
static void check_events(int found, bool may_be_twice)
{
    check(found != LOST, "the event is lost");
    check(found != OTHERS_LOST, "others are lost");
    check(found != NOT_AGAIN, "it can't be saved again");
    check(found == SAVED || found == LOST || found == OTHERS_LOST ||
          found == NOT_AGAIN || (found == TWICE && may_be_twice),
          "something else is wrong");
    check(!card_problem(), "the card");
}

/* A folder with a fault doesn't tell whether a save was cut off: the events
 * are shown, and can't be changed */
static int look_in_bad_folder(void)
{
    struct item item;
    int found = start_calendar();

    item_clear(&item);
    strcpy(item.title, "New");
    item.start.day = FIRST_DAY;
    return found == SAVED && store_add(&item) == UI_FILE_NOT_SAVED &&
           card_writes == 0 ? SAVED : OTHERS_LOST;
}

static int make_folder_long(void)
{
    char path[20];

    for (int i = 0; i < 40; i++) {
        snprintf(path, sizeof(path), "/other%d", i);
        put(path, "x");
    }
    return SAVED;
}

static void try_bad_folder(void)
{
    what = "a bad sector in the folder", when = 0, length = 0;
    card_put_back(empty_card);
    in_child(set_up_calendar, -1, NULL);
    in_child(make_folder_long, -1, NULL);
    card_bad_sector = card_last_folder_sector();
    check(in_child(look_in_bad_folder, -1, NULL) == SAVED,
          "all events, read only");
    card_bad_sector = -1;
}

static void try_moves(void)
{
    static const int lengths[] = { 1, 3, 8, 30, 100000 };
    long writes = 0;
    int result;

    card_put_back(empty_card);
    in_child(set_up_calendar, -1, NULL);
    card_copy(before);

    what = gets_time ? "memo gets a time" : "event becomes a memo";
    length = 0, when = 0;
    check(in_child(load_and_move, -1, &writes) == SAVED, "it moves");
    check_events(in_child(start_calendar, -1, NULL), false);
    for (when = 0; when < writes; when++) {
        card_put_back(before);
        in_child(load_and_move, when, NULL);
        check_events(in_child(start_calendar, -1, NULL), true);
    }
    for (unsigned i = 0; i < ARRAYLEN(lengths); i++)
        for (when = 0; when < 260; when++) {
            length = lengths[i];
            card_put_back(before);
            result = in_child(load_and_move, -1, NULL);
            check(result == SAVED || result == NOT_SAVED ||
                  result == HALF_SAVED, "a result");
            check_events(in_child(start_calendar, -1, NULL),
                         result != SAVED);
            card_put_back(before);
            check_events(in_child(move_and_go_on, -1, NULL),
                         result != SAVED);
        }
}

/* ---- the pins of Notes ---- */

#define PINS 12

static int pinned;

static void count_pin(const char *name)
{
    (void)name;
    pinned++;
}

static int set_up_pins(void)
{
    char name[24];

    for (int i = 0; i < PINS; i++) {
        snprintf(name, sizeof(name), "Note %d.txt", i);
        if (!pins_set(name, true))
            return NOT_SAVED;
    }
    return SAVED;
}

static int pin_and_go_on(void)
{
    bool is_saved;

    pins_recover();
    fail_from_now();
    is_saved = pins_set("New.txt", true);
    heal();
    if (is_saved && !pins_has("New.txt"))
        return LOST;
    if (!pins_set("New.txt", true) || !pins_has("New.txt"))
        return NOT_AGAIN;
    pins_for_each(count_pin);
    return pinned == PINS + 1 ? SAVED : OTHERS_LOST;
}

static void try_pins(void)
{
    static const int lengths[] = { 1, 3, 8, 30, 100000 };

    what = "a pin", length = 0, when = 0;
    card_put_back(empty_card);
    check(in_child(set_up_pins, -1, NULL) == SAVED, "pins");
    card_copy(before);
    for (unsigned i = 0; i < ARRAYLEN(lengths); i++)
        for (when = 0; when < 450; when++) {
            int found;

            length = lengths[i];
            card_put_back(before);
            found = in_child(pin_and_go_on, -1, NULL);
            check(found != NOT_AGAIN, "it can't be saved again");
            check(found == SAVED || found == NOT_AGAIN, "pins are lost");
        }
}

/* ---- a note goes to the Deleted folder of Notes, or back ---- */

#define NOTE "/Notes/A note with a long name.txt"
#define DELETED "/Notes/Deleted"
#define DELETED_NOTE DELETED "/A note with a long name.txt"
/* where it goes if the card doesn't tell that a name is free */
#define OTHER_NAME DELETED "/A note with a long name %d.txt"
#define MOST_NAMES 40
#define NOTE_SIZE 1800

static char note_text[NOTE_SIZE + 1];
static int other_notes;                 /* they fill the folders' sectors */

static int set_up_note(void)
{
    char path[40];

    rbfs_mkdir("/Notes");
    rbfs_mkdir(DELETED);
    for (int i = 0; i < other_notes; i++) {
        snprintf(path, sizeof(path), i % 2 ? DELETED "/%d.txt"
                                           : "/Notes/%d.txt", i);
        put(path, "another");
    }
    put(NOTE, note_text);
    return SAVED;
}

static int move_note(void)
{
    char path[MAX_PATH] = NOTE;
    bool has_moved;

    fail_from_now();
    has_moved = card_move_to(path, DELETED);
    heal();
    if (!strcmp(path, NOTE) == has_moved)
        return OTHERS_LOST;
    return has_moved ? SAVED : NOT_SAVED;
}

/* As when Notes shows the folder. 1: whole, 0: not there */
static int look_at_note(const char *path)
{
    static char found[NOTE_SIZE + 100];
    int file, size;

    if (!ui_file_recover(path))
        return -1;
    file = open(path, O_RDONLY);
    if (file < 0)
        return 0;
    size = read(file, found, sizeof(found));
    close(file);
    return size == NOTE_SIZE && !memcmp(found, note_text, size) ? 1 : -1;
}

static int find_note(void)
{
    int old = look_at_note(NOTE), new = look_at_note(DELETED_NOTE);
    char path[MAX_PATH];

    for (int i = 2; i < MOST_NAMES; i++) {
        int other;

        snprintf(path, sizeof(path), OTHER_NAME, i);
        other = look_at_note(path);
        new = new && other ? -1 : new + other;
    }
    if (old < 0 || new < 0)
        return OTHERS_LOST;
    return !old && !new ? LOST : old && new ? TWICE : new ? SAVED : NOT_SAVED;
}

static void check_note(int result)
{
    int found = in_child(find_note, -1, NULL);

    check(found != LOST, "the note is lost");
    check(found == SAVED || found == NOT_SAVED || found == TWICE ||
          found == LOST, "the note isn't whole");
    check(result < 0 || result == found ||
          (result == NOT_SAVED && found == TWICE), "it says so");
    check(!card_problem(), "the card");
}

static void try_moving_note(void)
{
    static const int lengths[] = { 1, 3, 8, 30, 100000 };
    long writes = 0;

    for (int i = 0; i < NOTE_SIZE; i++)
        note_text[i] = 'a' + i % 23;
    what = "a note moves", length = 0;
    for (other_notes = 0; other_notes < 20; other_notes++) {
        when = 0;
        card_put_back(empty_card);
        in_child(set_up_note, -1, NULL);
        card_copy(before);
        check(in_child(move_note, -1, &writes) == SAVED, "it moves");
        check_note(SAVED);
        for (; when < writes; when++) {
            card_put_back(before);
            in_child(move_note, when, NULL);
            check_note(-1);
        }
    }
    for (unsigned i = 0; i < ARRAYLEN(lengths); i++)
        for (when = 0; when < 80; when++) {
            length = lengths[i];
            card_put_back(before);
            check_note(in_child(move_note, -1, NULL));
        }
    what = "a note moves, and the card can't be read", length = 0;
    for (other_notes = 0; other_notes < 20; other_notes += 3) {
        card_put_back(empty_card);
        in_child(set_up_note, -1, NULL);
        card_copy(before);
        for (when = 0; when < 200; when++) {
            card_put_back(before);
            card_failing_reads = (struct calls){ when, when + 1 };
            in_child(move_note, -1, NULL);
            card_failing_reads = (struct calls){ 0, 0 };
            check_note(-1);
        }
    }
    what = "a note moves on a full card", length = 0;
    for (when = 0; when < 12; when++) {
        card_put_back(before);
        card_fill(when);
        check(in_child(move_note, -1, NULL) == SAVED, "it moves");
        check_note(SAVED);
    }
}

/* ---- what Scoreboard and Dice keep ---- */

#define GAMES 300

static int save_games(void)
{
    char games[GAMES];

    memset(games, 'g', sizeof(games));
    return safe_file_write("games.dat", 1, games, sizeof(games)) ? SAVED
                                                                 : NOT_SAVED;
}

/* As the apps do: without a file they start anew, and save that */
static int start_with_games(void)
{
    char games[GAMES];
    bool is_read;

    fail_from_now();
    is_read = safe_file_read("games.dat", 1, games, sizeof(games));
    heal();
    if (!is_read) {
        memset(games, 0, sizeof(games));
        safe_file_write("games.dat", 1, games, sizeof(games));
    }
    return safe_file_read("games.dat", 1, games, sizeof(games)) &&
           games[0] == 'g' && games[GAMES - 1] == 'g' ? SAVED : LOST;
}

/* A save that fails doesn't stop the ones after it */
static int save_games_again(void)
{
    char games[GAMES];

    safe_file_read("games.dat", 1, games, sizeof(games));
    memset(games, 'h', sizeof(games));
    fail_from_now();
    safe_file_write("games.dat", 1, games, sizeof(games));
    heal();
    games[0] = 'g';
    return safe_file_write("games.dat", 1, games, sizeof(games)) &&
           safe_file_read("games.dat", 1, games, sizeof(games)) &&
           games[0] == 'g' && games[1] == 'h' ? SAVED : NOT_AGAIN;
}

static void try_games(void)
{
    static const int lengths[] = { 1, 2, 3, 8 };

    what = "games", length = 0, when = 0;
    card_put_back(empty_card);
    check(in_child(save_games, -1, NULL) == SAVED, "games");
    card_copy(before);
    for (unsigned i = 0; i < ARRAYLEN(lengths); i++)
        for (when = 0; when < 20; when++) {
            length = lengths[i];
            card_put_back(before);
            check(in_child(start_with_games, -1, NULL) == SAVED,
                  "games are lost");
            card_put_back(before);
            check(in_child(save_games_again, -1, NULL) == SAVED,
                  "games can't be saved again");
        }
}

int main(void)
{
    card_make();
    card_copy(empty_card);
    for (int i = 0; i < 2; i++) {
        gets_time = i;
        try_moves();
    }
    try_bad_folder();
    try_pins();
    try_moving_note();
    try_games();
    printf("%ld checks of what apps save, %ld failed\n", tried, failures);
    return failures != 0;
}
