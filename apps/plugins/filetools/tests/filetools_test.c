/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "support.h"
#include "../finder.h"
#include "../folder_count.h"
#include "../folder_names.h"
#include "../hash_list.h"
#include "../numbers.h"
#include "../paths.h"
#include "../play_time.h"
#include "../playlist_file.h"

static int failures;

#define CHECK(condition, ...) \
    do { \
        if (!(condition)) { \
            failures++; \
            printf("%s:%d: %s: ", __func__, __LINE__, #condition); \
            printf(__VA_ARGS__); \
            putchar('\n'); \
        } \
    } while (0)
#define CHECK_TEXT(text, wanted) \
    do { \
        const char *got = (text); \
        CHECK(strcmp(got, wanted) == 0, "'%s', not '%s'", got, wanted); \
    } while (0)

static void check_all_closed(void)
{
    CHECK(card_open_files() == 0, "%d files open", card_open_files());
    CHECK(card_open_folders() == 0, "%d folders open", card_open_folders());
    CHECK(card_most_folders() <= 1, "%d at once", card_most_folders());
}

/* Bytes of all kinds, more often the ones that mean something */
static void random_text(char *text, int size)
{
    static const char common[] = "/\\. :*#\r\n\xC3\xA4\xCC\x81" "aB0f";
    int length = rand() % size;

    for (int i = 0; i < length; i++)
        text[i] = rand() % 2 ? common[rand() % (sizeof(common) - 1)]
                             : rand() % 255 + 1;
    text[length] = '\0';
}

/* ---- text ---- */

static bool matches(const char *typed, const char *name)
{
    struct text_query query;

    return query_set(&query, typed) && query_matches(&query, name);
}

static void test_match(void)
{
    static const struct { const char *typed, *name; bool is_match; } cases[] = {
        { "bjork", "Björk - Jóga.mp3", true },
        { "BJÖRK joga", "bjork joga", true },
        { "Björk", "Bjo\xCC\x88rk.mp3", true },     /* as a Mac writes it */
        { "strasse", "Straße.mp3", true }, { "aeon", "Æon", true },
        { "oeuvre", "Œuvre", true }, { "ngo", "Ngô Thụy Miên", true },
        { "lodz", "Łódź", true }, { "istanbul", "İstanbul", true },
        { "привет", "ПРИВЕТ, Мир.txt", true }, { "елка", "Ёлка", true },
        { "αγαπη", "ΑΓΆΠΗ", true }, { "οδος", "ΟΔΟΣ", true },
        { "曲", "新しい曲.flac", true },
        { "help beatles", "The Beatles - Help!.mp3", true },
        { "help stones", "The Beatles - Help!.mp3", false },
        { "*.mp3", "a.MP3", true }, { "*.mp3", "a.flac", false },
        { "don't", "Don’t stop", true }, { "   ", "x", false },
        { "", "x", false }, { "**", "x", false }, { "z", "", false },
        { "a b c d", "dcba", true }, { "a", "\xC3", false },
    };

    for (unsigned i = 0; i < ARRAYLEN(cases); i++)
        CHECK(matches(cases[i].typed, cases[i].name) == cases[i].is_match,
              "'%s' in '%s'", cases[i].typed, cases[i].name);
}

static void test_random_text(void)
{
    for (int i = 0; i < 200000; i++) {
        char typed[TYPED_SIZE], name[MAX_PATH], folded[20];

        random_text(typed, sizeof(typed));
        random_text(name, sizeof(name));
        text_fold(folded, sizeof(folded), name);
        CHECK(strlen(folded) < sizeof(folded), "%zu", strlen(folded));
        /* what was typed is found in itself */
        if (matches(typed, "") || strlen(typed) == 0)
            continue;
        struct text_query query;
        if (query_set(&query, typed))
            CHECK(query_matches(&query, typed), "round %d", i);
    }
}

static void test_paths(void)
{
    static const struct { const char *folder, *written, *path; } cases[] = {
        { "/Music/Lists", "a.mp3", "/Music/Lists/a.mp3" },
        { "/Music/Lists", "../a.mp3", "/Music/a.mp3" },
        { "/Music", "../../../a.mp3", "/a.mp3" },
        { "/Music", "./b//c.mp3", "/Music/b/c.mp3" },
        { "/Music", "/b/c.mp3", "/b/c.mp3" },
        { "/Music", "C:\\Users\\b\\..\\c.mp3", "/Users/c.mp3" },
        { "/Music", "b\\c.mp3", "/Music/b/c.mp3" },
        { "/", "x..y/..z", "/x..y/..z" }, { "/Music", "", NULL },
        { "/Music", "C:\\", "/" },
    };
    char path[MAX_PATH], text[MAX_PATH];

    for (unsigned i = 0; i < ARRAYLEN(cases); i++) {
        bool resolved = path_resolve(path, cases[i].folder, cases[i].written);
        CHECK(resolved == (cases[i].path != NULL), "%s", cases[i].written);
        if (resolved && cases[i].path)
            CHECK_TEXT(path, cases[i].path);
    }
    path_folder(path, "/a.mp3");
    CHECK_TEXT(path, "/");
    path_folder(path, "/b/c/a.mp3");
    CHECK_TEXT(path, "/b/c");
    CHECK_TEXT(path_below("/a/b", "/"), "a/b");
    CHECK_TEXT(path_below("/a/b", "/a"), "b");
    CHECK(!path_below("/ab/c", "/a"), "another folder");
    CHECK_TEXT(path_folder_name(text, "/a/b/c"), "a/b");
    CHECK_TEXT(path_folder_name(text, "/a"), "The card");
    for (int i = 0; i < 200000; i++) {
        char written[400];
        random_text(written, sizeof(written));
        if (path_resolve(path, "/Music/Lists", written))
            CHECK(path[0] == '/' && strlen(path) < MAX_PATH &&
                  !strstr(path, "/../") && !strstr(path, "//"), "'%s'", path);
    }
}

static void test_kinds(void)
{
    char text[32];

    CHECK(kind_of_file("a.MP3") == KIND_MUSIC, "mp3");
    CHECK(kind_of_file("a.jpg.m3u8") == KIND_PLAYLIST, "m3u8");
    CHECK(kind_of_file("._a.mp3") == KIND_OTHER, "a Mac's");
    CHECK(kind_of_file("a.JPeG") == KIND_PICTURE, "jpeg");
    CHECK(kind_of_file("jpg") == KIND_OTHER, "no extension");
    CHECK(kind_of_file("") == KIND_OTHER && kind_of_file("a.") == KIND_OTHER,
          "nothing");
    CHECK_TEXT(kind_describe(text, sizeof(text), "a.flac"), "Music, .flac");
    CHECK_TEXT(kind_describe(text, sizeof(text), "a.longextension"), "File");
}

static void test_numbers(void)
{
    char text[32];

    CHECK_TEXT(format_number(text, sizeof(text), 999), "999");
    CHECK_TEXT(format_number(text, sizeof(text), 20007), "20,007");
    CHECK_TEXT(format_number(text, sizeof(text), 4000000012u),
               "4000,000,012");
    CHECK_TEXT(format_file_time(text, sizeof(text), 0), "1 Jan 1970, 00:00");
}

static void test_file_time(void)
{
    char text[32];

    CHECK_TEXT(format_file_time(text, sizeof(text), 0), "1 Jan 1970, 00:00");
    rb->global_settings->timeformat = 1;
    CHECK_TEXT(format_file_time(text, sizeof(text), 0),
               "1 Jan 1970, 12:00 AM");
    rb->global_settings->timeformat = 0;
}

/* ---- the card ---- */

#define WIDE_FOLDERS 2000
#define SONGS_EACH   9

static char long_name[256];
static int card_files, card_folders;

static void add_file(const char *path, int size)
{
    card_file(path, size);
    card_files++;
}

/* Of folders with names of one letter, as deep as a path can go */
static void make_deep_folder(void)
{
    char path[MAX_PATH] = "/deep";

    card_folders++;
    while (strlen(path) + 10 < MAX_PATH) {
        strcat(path, "/d");
        card_folders++;
    }
    strcat(path, "/end.mp3");
    add_file(path, 1);
}

static void make_card(void)
{
    char path[2 * MAX_PATH];

    memset(long_name, 'n', 251);
    strcpy(long_name + 251, ".mp3");
    for (int i = 0; i < WIDE_FOLDERS; i++)
        for (int song = 0; song < SONGS_EACH; song++) {
            snprintf(path, sizeof(path), "/wide/Album %04d/%d Sóng.mp3", i,
                     song);
            add_file(path, i == 77 ? 1000 : 10);
        }
    for (int i = 0; i < 2000; i++) {
        snprintf(path, sizeof(path), "/full/file %04d.txt", i);
        add_file(path, i == 5 ? 5000 : 1);
    }
    snprintf(path, sizeof(path), "/%s", long_name);
    add_file(path, 3);
    make_deep_folder();
    add_file("/Pictures/Sóng.JPG", 10);
    add_file("/Lists/song.m3u8", 10);
    add_file("/.rockbox/hidden song.mp3", 10);
    add_file("/.rockbox/rocks/x", 1);
    card_folders += WIDE_FOLDERS + 6;   /* wide, full, Pictures, Lists and
                                         * two for Rockbox */
}

static int find(struct search search)
{
    CHECK(finder_start(&search) == FINDER_STARTED, "'%s'", search.typed);
    while (finder_step())
        ;
    CHECK(card_open_folders() == 0, "%d folders open", card_open_folders());
    return results_count();
}

static void check_result(int index, const char *part, enum file_kind kind)
{
    const struct result *result = results_get(index);

    CHECK(result, "%d is missing", index);
    if (result)
        CHECK(strstr(result->path, part) && result->kind == kind, "%s",
              result->path);
}

static void test_find(void)
{
    struct search search = { "song", "/", FILTER_ALL, 0 }, last;
    int songs = WIDE_FOLDERS * SONGS_EACH;

    /* results stay open while they show */
    CHECK(finder_start(&search) == FINDER_STARTED, "start");
    while (finder_step())
        for (int i = MAX(results_count() - 3, 0); i < results_count(); i++)
            CHECK(results_get(i), "%d while it runs", i);
    CHECK(results_count() == songs + 2, "%d", results_count());
    CHECK(results_are_complete() && !finder_was_cut_short(), "complete");
    for (int i = 0; i < results_count(); i += 37)
        CHECK(results_get(i) && matches("song", results_get(i)->path), "%d",
              i);
    CHECK(!results_get(-1) && !results_get(results_count()), "outside");
    CHECK(card_open_files() == 1 && card_open_folders() == 0, "open");
    results_close();

    CHECK(results_open_last(&last), "last");
    CHECK(memcmp(&last, &search, sizeof(last)) == 0, "the same search");
    CHECK(results_count() == songs + 2, "%d", results_count());
    check_result(songs, "ng", results_get(songs)->kind);
    results_close();
    check_all_closed();
}

static void test_filters(void)
{
    static const struct { struct search search; int count; } cases[] = {
        { { "song", "/", FILTER_PICTURES, 0 }, 1 },
        { { "song", "/", FILTER_PLAYLISTS, 0 }, 1 },
        { { "file 000*.txt", "/", FILTER_TEXT, 0 }, 11 },
        { { "file", "/full", FILTER_MUSIC, 0 }, 0 },
        { { "album 0077", "/", FILTER_ALL, 0 }, 1 },
        { { "end", "/", FILTER_MUSIC, 0 }, 1 },
        { { "nnnn", "/", FILTER_ALL, 0 }, 1 },
        { { "song", "/.rockbox", FILTER_ALL, 0 }, 1 },
        { { "song", "/Pictures", FILTER_ALL, 0 }, 1 },
    };

    for (unsigned i = 0; i < ARRAYLEN(cases); i++) {
        struct search search = cases[i].search;
        CHECK(finder_start(&search) == FINDER_STARTED, "%u", i);
        while (finder_step())
            ;
        CHECK(results_count() == cases[i].count, "%u: %d, not %d", i,
              results_count(), cases[i].count);
        results_close();
        check_all_closed();
    }
}

static void test_find_trouble(void)
{
    struct search search = { "song", "/", FILTER_ALL, 0 };

    settings.dirfilter = SHOW_ALL;
    CHECK(find((struct search){ "hidden", "/", FILTER_ALL, 0 }) == 1,
          "hidden files where Files shows them");
    results_close();
    settings.dirfilter = SHOW_SUPPORTED;

    strcpy(search.place, "/gone");
    CHECK(finder_start(&search) == FINDER_NO_PLACE, "no folder");
    strcpy(search.place, "/");
    strcpy(search.typed, " * ");
    CHECK(finder_start(&search) == FINDER_NO_WORDS, "no words");
    strcpy(search.typed, "song");
    card_set_room(3);
    CHECK(finder_start(&search) == FINDER_CARD_FULL, "full at once");
    card_set_room(20000);
    CHECK(finder_start(&search) == FINDER_STARTED, "room for some");
    while (finder_step())
        ;
    CHECK(finder_was_cut_short() && !results_are_complete(), "cut short");
    CHECK(results_count() > 50 && results_count() < 80, "%d",
          results_count());
    for (int i = 0; i < results_count(); i++)
        CHECK(results_get(i), "%d of what fitted", i);
    card_set_room(-1);

    /* stopped anywhere */
    for (int steps = 1; steps < 3000; steps += 171) {
        finder_start(&search);
        for (int i = 0; i < steps; i++)
            finder_step();
        finder_stop();
        CHECK(!results_are_complete() && !finder_is_running(), "stopped");
        results_close();
        check_all_closed();
    }
}

static void test_damaged_results(void)
{
    struct search last;

    for (int i = 0; i < 300; i++) {
        find((struct search){ "end", "/deep", FILTER_ALL, 0 });
        results_close();
        int fd = rb->open(PLUGIN_DATA_DIR "/findfiles.dat", O_RDWR);
        for (int bytes = 0; bytes < 20; bytes++) {
            unsigned char damage = rand();
            rb->lseek(fd, rand() % (i % 2 ? 620 : 12), SEEK_SET);
            CHECK(rb->write(fd, &damage, 1) == 1, "write");
        }
        rb->close(fd);
        if (results_open_last(&last))
            for (int index = 0; index < MIN(results_count(), 50); index++)
                results_get(index);
        results_close();
    }
    check_all_closed();
}

static void test_count(void)
{
    static struct folder_count count;

    CHECK(folder_count_start(&count, "/"), "start");
    while (folder_count_step())
        ;
    check_all_closed();
    /* and the list of results that the tests before made */
    CHECK((int)count.files == card_files + 1, "%u files, not %d",
          count.files, card_files + 1);
    CHECK((int)count.folders == card_folders, "%u folders, not %d",
          count.folders, card_folders);
    CHECK(count.complete && count.not_counted == 0, "%d", count.not_counted);
    CHECK_TEXT(largest_name(&count.largest, 0), "wide");
    CHECK(count.largest.items[0].bytes == (WIDE_FOLDERS - 1) * SONGS_EACH *
          10 + SONGS_EACH * 1000, "%d", (int)count.largest.items[0].bytes);

    folder_count_start(&count, "/wide");
    while (folder_count_step())
        ;
    CHECK(count.largest.count == LARGEST_COUNT, "%d", count.largest.count);
    CHECK_TEXT(largest_name(&count.largest, 0), "Album 0077");
    folder_count_start(&count, "/full");
    while (folder_count_step())
        ;
    CHECK_TEXT(largest_name(&count.largest, 0), "file 0005.txt");
    CHECK(count.kinds[KIND_TEXT] == 2000, "%u", count.kinds[KIND_TEXT]);
    CHECK(!folder_count_start(&count, "/gone") && !folder_count_step(),
          "gone");
    folder_count_start(&count, "/");
    folder_count_step();
    CHECK(folder_count_is_running(), "runs");
    folder_count_stop();
    CHECK(!folder_count_is_running() && !count.complete, "stopped");
    check_all_closed();
}

static void test_largest(void)
{
    static struct largest largest;
    uint64_t sizes[500];
    char name[256];

    memset(&largest, 0, sizeof(largest));
    for (int i = 0; i < 500; i++) {
        int length = rand() % 255 + 1;
        memset(name, 'a' + i % 26, length);
        name[length] = '\0';
        sizes[i] = rand() % 10000;
        largest_add(&largest, name, KIND_OTHER, sizes[i]);
        CHECK(largest.names_used <= LARGEST_NAMES_SIZE && largest.count > 0,
              "%d", largest.names_used);
        for (int j = 1; j < largest.count; j++)
            CHECK(largest.items[j - 1].bytes >= largest.items[j].bytes,
                  "order");
    }
    for (int i = 0; i < 500; i++)
        CHECK(sizes[i] <= largest.items[0].bytes, "the largest is there");
}

static void test_folder_names(void)
{
    CHECK(folder_names_open("/"), "open");
    CHECK(folder_names_count() == 5, "%d", folder_names_count());
    CHECK_TEXT(folder_names_get(0), "deep");
    CHECK(!folder_names_open("/gone"), "gone");
    CHECK_TEXT(folder_names_get(4), "wide");

    static bool seen[WIDE_FOLDERS];
    CHECK(folder_names_open("/wide"), "wide");
    CHECK(folder_names_count() == WIDE_FOLDERS, "%d", folder_names_count());
    for (int i = 0; i < WIDE_FOLDERS; i++) {
        int number = atoi(folder_names_get(i) + strlen("Album "));
        CHECK(!seen[number], "%d twice", number);
        seen[number] = true;
    }
    for (int i = WIDE_FOLDERS - 1; i >= 0; i -= 13)
        CHECK(*folder_names_get(i), "%d backwards", i);
    check_all_closed();
}

/* ---- playlists ---- */

static void test_playlist(void)
{
    static struct playlist_file playlist;
    char text[1200];

    snprintf(text, sizeof(text),
             "\xEF\xBB\xBF#EXTM3U\r\n#EXTINF:12,Mira - Lights\r\n"
             "..\\Pictures\\a.mp3\r\n\r\n/b.mp3\n%0600d\n"
             "#EXTINF:3,no comma after\nlast.mp3", 7);
    card_text("/Lists/a.m3u", text);
    CHECK(playlist_file_open(&playlist, "/Lists/a.m3u"), "open");
    static const char *const songs[][2] = {
        { "/Pictures/a.mp3", "Mira - Lights" }, { "/b.mp3", "" },
        { "/Lists/last.mp3", "no comma after" },
    };
    int count = 0;
    enum playlist_found found;
    while ((found = playlist_file_next(&playlist)) != PLAYLIST_DONE) {
        if (found != PLAYLIST_SONG)
            continue;
        CHECK(count < 3, "%s", playlist.path);
        CHECK_TEXT(playlist.path, songs[count][0]);
        CHECK_TEXT(playlist.title, songs[count][1]);
        count++;
    }
    CHECK(count == 3 && playlist.position == playlist.size, "%d", count);
    playlist_file_close(&playlist);

    card_text("/Lists/old.m3u", "caf\xE9.mp3\n");
    playlist_file_open(&playlist, "/Lists/old.m3u");
    CHECK(playlist_file_next(&playlist) == PLAYLIST_SONG, "codepage");
    CHECK_TEXT(playlist.path, "/Lists/café.mp3");
    playlist_file_close(&playlist);

    card_text("/Lists/a.m3u", text);
    CHECK(find((struct search){ "mira", "/Lists/a.m3u", FILTER_ALL, 1 }) == 1,
          "by its title: %d", results_count());
    check_result(0, "/Pictures/a.mp3", KIND_MUSIC);
    results_close();
    for (int i = 0; i < 3000; i++) {
        random_text(text, sizeof(text));
        card_text("/Lists/a.m3u", text);
        playlist_file_open(&playlist, "/Lists/a.m3u");
        while (playlist_file_next(&playlist) != PLAYLIST_DONE)
            ;
        playlist_file_close(&playlist);
    }
    check_all_closed();
}

static void count_time(struct play_time *time)
{
    while (play_time_step())
        CHECK(play_time_progress(time) >= 0 &&
              play_time_progress(time) <= 1000, "%d",
              play_time_progress(time));
}

static void check_time(struct play_time *time, int played, int left)
{
    CHECK(play_time_played(time).milliseconds == (uint64_t)played * 1000,
          "played %d, not %d",
          (int)(play_time_played(time).milliseconds / 1000), played);
    CHECK(play_time_left(time).milliseconds == (uint64_t)left * 1000,
          "left %d, not %d", (int)(play_time_left(time).milliseconds / 1000),
          left);
}

static void test_play_time(void)
{
    static const char *const songs[] = {
        "/A/1.mp3", "/A/2.mp3", "/B/3.mp3", "/B/4.mp3", "/B/gone.mp3",
        "/C/5.mp3",
    };
    static const int lengths[] = { 10, 20, 40, 80, 0, 160 };
    static struct play_time time;

    for (int i = 0; i < 6; i++)
        if (lengths[i])
            card_file(songs[i], lengths[i]);
    /* in order; song 3 of 6 plays */
    player_set_playlist(songs, 6, 0, 2, true, 5000);
    CHECK(play_time_start_current(&time, false), "start");
    count_time(&time);
    check_time(&time, 30 + 5, 35 + 80 + 160);
    CHECK(time.failed == 1 && play_time_total(&time).songs == 5, "%d %d",
          time.failed, play_time_total(&time).songs);

    /* the next song */
    player_set_playlist(songs, 6, 0, 3, true, 1000);
    CHECK(play_time_follow(&time), "followed");
    check_time(&time, 70 + 1, 79 + 160);
    player_set_playlist(songs, 6, 0, 0, true, 1000);
    CHECK(!play_time_follow(&time), "back to the first");

    /* the playlist begins at its fourth: 80, gone, 160, 10, 20, 40 */
    player_set_playlist(songs, 6, 3, 0, true, 0);
    play_time_start_current(&time, false);
    count_time(&time);
    check_time(&time, 240, 70);

    /* only this album; and with the player stopped */
    settings.single_mode = SINGLE_MODE_ALBUM;
    player_set_playlist(songs, 6, 0, 2, false, 4000);
    CHECK(play_time_start_current(&time, true), "album");
    CHECK_TEXT(play_time_tag_name(), "Album");
    CHECK_TEXT(play_time_tag_text(), "B");
    count_time(&time);
    check_time(&time, 4, 36 + 80);
    settings.single_mode = SINGLE_MODE_OFF;

    player_set_playlist(songs, 0, 0, 0, false, 0);
    CHECK(!play_time_start_current(&time, false), "no playlist");
    player_set_playlist(songs + 4, 1, 0, 0, false, 9);
    play_time_start_current(&time, false);
    count_time(&time);
    check_time(&time, 0, 0);

    card_text("/A/list.m3u8", "1.mp3\n2.mp3\n../C/5.mp3\nnot there.mp3\n");
    CHECK(play_time_start_file(&time, "/A/list.m3u8"), "file");
    count_time(&time);
    check_time(&time, 0, 190);
    CHECK(time.amount == 4 && time.failed == 1, "%d %d", time.amount,
          time.failed);
    CHECK(!play_time_start_file(&time, "/gone.m3u"), "gone");
    play_time_start_file(&time, "/A/list.m3u8");
    play_time_step();
    play_time_stop();
    check_all_closed();
}

/* ---- checksums ---- */

#define HASH_OF_ABC "900150983cd24fb0d6963f7d28e17f72"

static const char *hash_whole(const char *path)
{
    enum hash_state state;

    CHECK(hash_start(path), "%s", path);
    while ((state = hash_step()) == HASH_RUNNING)
        ;
    CHECK(state == HASH_DONE, "%s", path);
    return hash_text();
}

static void test_hash_lines(void)
{
    static const struct { const char *line, *name; } cases[] = {
        { HASH_OF_ABC "  a b.mp3\r", "a b.mp3" },
        { HASH_OF_ABC " *a.mp3", "a.mp3" }, { HASH_OF_ABC, "" },
        { "\xEF\xBB\xBF" HASH_OF_ABC "  x", "x" },
        { HASH_OF_ABC "0  x", NULL }, { "; comment", NULL }, { "", NULL },
        { "900150983CD24FB0D6963F7D28E17F72\tx", "" },
    };
    struct hash_line parsed;
    char line[400];

    for (unsigned i = 0; i + 1 < ARRAYLEN(cases); i++) {
        strcpy(line, cases[i].line);
        bool is_line = hash_line_parse(line, &parsed);
        CHECK(is_line == (cases[i].name != NULL), "%s", cases[i].line);
        if (is_line)
            CHECK_TEXT(parsed.name, cases[i].name);
    }
    for (int i = 0; i < 100000; i++) {
        random_text(line, sizeof(line));
        hash_line_parse(line, &parsed);
    }
}

static void test_compare(void)
{
    char list[MAX_PATH];

    card_text("/sums/abc.mp3", "abc");
    CHECK_TEXT(hash_whole("/sums/abc.mp3"), HASH_OF_ABC);
    CHECK(hash_compare("/sums/abc.mp3", HASH_OF_ABC, list) == HASH_UNKNOWN,
          "no list");
    card_text("/sums.md5sum", "0" HASH_OF_ABC "\n" HASH_OF_ABC
              "  sums/ABC.mp3\n");
    CHECK(hash_compare("/sums/abc.mp3", HASH_OF_ABC, list) == HASH_SAME,
          "the folder's");
    CHECK_TEXT(list, "/sums.md5sum");
    card_text("/sums/abc.mp3.md5", "00000000000000000000000000000000\n");
    CHECK(hash_compare("/sums/abc.mp3", HASH_OF_ABC, list) == HASH_DIFFERENT,
          "its own");
    card_remove("/sums/abc.mp3.md5");
    card_text("/sums/in/deep/abc.mp3", "abc");
    card_text("/sums.md5sum", HASH_OF_ABC "  sums/in/deep/abc.mp3\n");
    CHECK(hash_compare("/sums/in/deep/abc.mp3", HASH_OF_ABC, list) ==
          HASH_SAME, "a list further up");
    card_remove("/sums/in/deep/abc.mp3");
    card_remove("/sums.md5sum");
    check_all_closed();
}

static void test_lists(void)
{
    static struct list_writer writer;
    static struct list_check check;
    char path[MAX_PATH];

    card_text("/sums/in/x.bin", "");
    card_file("/sums/in/y.bin", 100000);
    CHECK(list_writer_start(&writer, "/sums") == LIST_STARTED, "write");
    while (list_writer_step())
        ;
    CHECK(writer.files == 3 && !writer.failed && writer.bytes == 100003,
          "%d %d", writer.files, writer.failed);
    list_writer_stop(true);
    CHECK(list_writer_start(&writer, "/sums") == LIST_EXISTS, "again");
    CHECK_TEXT(writer.list, "/sums.md5sum");

    card_text("/sums/in/x.bin", "changed");
    card_remove("/sums/in/y.bin");
    CHECK(list_check_start(&check, "/sums.md5sum"), "check");
    while (list_check_step())
        ;
    CHECK(check.good == 1 && check.bad == 2 && check.complete, "%d %d",
          check.good, check.bad);
    for (int i = 0; i < 2; i++) {
        CHECK(list_check_problem(&check, i, path), "problem %d", i);
        CHECK(strcmp(path, check.problems[i].kind == PROBLEM_MISSING
                           ? "/sums/in/y.bin" : "/sums/in/x.bin") == 0,
              "%s", path);
    }
    /* the computer's own md5sum agrees with what was written */
    card_remove("/sums.md5sum");
    list_writer_start(&writer, "/sums");
    while (list_writer_step())
        ;
    list_writer_stop(true);
    CHECK(system("cd card && md5sum --quiet -c sums.md5sum") == 0, "md5sum");
    card_remove("/sums.md5sum");

    /* stopped, and with a full card: no half list stays */
    list_writer_start(&writer, "/full");
    for (int i = 0; i < 50; i++)
        list_writer_step();
    list_writer_stop(false);
    CHECK(!rb->file_exists("/full.md5sum"), "half a list");
    card_set_room(500);
    list_writer_start(&writer, "/full");
    while (list_writer_step())
        ;
    CHECK(writer.write_failed, "full");
    list_writer_stop(true);
    card_set_room(-1);
    CHECK(!rb->file_exists("/full.md5sum"), "half a list");
    check_all_closed();
}

static void test_random_lists(void)
{
    static struct list_check check;
    char text[2000], path[MAX_PATH];

    for (int i = 0; i < 1000; i++) {
        random_text(text, sizeof(text) - 200);
        for (int line = rand() % 3; line >= 0; line--)
            strcat(text, "\n" HASH_OF_ABC "  abc.mp3");
        card_text("/sums/r.md5", text);
        list_check_start(&check, "/sums/r.md5");
        while (list_check_step())
            ;
        for (int problem = 0; problem < MIN(check.bad, MAX_PROBLEMS);
             problem++)
            CHECK(list_check_problem(&check, problem, path), "%d", problem);
    }
    check_all_closed();
}

int main(int argc, char **argv)
{
    if (argc < 2)
        return 2;
    setvbuf(stdout, NULL, _IOLBF, 0);
    srand(1);
    settings.dirfilter = SHOW_SUPPORTED;
    card_use(argv[1]);
    make_card();
    printf("%d files in %d folders\n", card_files, card_folders);

    test_match();
    test_random_text();
    test_paths();
    test_kinds();
    test_numbers();
    test_file_time();
    test_find();
    test_filters();
    test_find_trouble();
    test_damaged_results();
    test_largest();
    test_folder_names();
    test_count();
    test_playlist();
    test_play_time();
    test_hash_lines();
    test_compare();
    test_lists();
    test_random_lists();
    printf("%d failures\n", failures);
    return failures > 0;
}
